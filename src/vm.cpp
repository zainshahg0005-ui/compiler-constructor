#include "vm.h"
#include <algorithm>
#include <cstdlib>
#include <iomanip>
#include <sstream>

VMValue VirtualMachine::pop(int line) {
    if (stack_.empty()) {
        throw VMRuntimeError("Operand stack underflow.", line, "E0400");
    }
    VMValue val = std::move(stack_.back());
    stack_.pop_back();
    return val;
}

void VirtualMachine::recordCall(const std::string& fnName) {
    profile_[fnName].calls++;
}

void VirtualMachine::recordOp(const std::string& fnName) {
    profile_[fnName].ops++;
}

std::string VirtualMachine::formatValue(const VMValue& v) const {
    if (v.kind == VMValue::Kind::OBJ_REF) {
        if (v.intVal >= 0 && static_cast<size_t>(v.intVal) < heapObjects_.size() && program_) {
            int cid = heapObjects_[v.intVal].classId;
            return "<" + program_->classes[cid].name + "#" + std::to_string(v.intVal) + ">";
        }
        return "<obj#null>";
    }
    if (v.kind == VMValue::Kind::ARR_REF) {
        if (v.intVal >= 0 && static_cast<size_t>(v.intVal) < heapArrays_.size()) {
            const auto& arr = heapArrays_[v.intVal];
            std::ostringstream oss;
            oss << "[";
            for (size_t i = 0; i < arr.elements.size(); ++i) {
                if (i > 0) oss << ", ";
                oss << formatValue(arr.elements[i]);
            }
            oss << "]";
            return oss.str();
        }
        return "<arr#null>";
    }
    return v.toString();
}

int VirtualMachine::currentLine() const {
    if (frames_.empty() || !program_) return 1;
    const CallFrame& f = frames_.back();
    const auto& fn = program_->functions[f.funcIndex];
    if (f.ip < fn.code.size()) return fn.code[f.ip].line;
    if (!fn.code.empty()) return fn.code.back().line;
    return 1;
}

static VMValue defaultValForType(const TypeRef& t) {
    switch (t.kind) {
        case DataType::DOUBLE: return VMValue::makeDouble(0.0);
        case DataType::BOOL: return VMValue::makeBool(false);
        case DataType::STRING: return VMValue::makeString("");
        default: return VMValue::makeInt(0);
    }
}

void VirtualMachine::start(const BytecodeProgram& program, const std::string& stdinData,
                           const std::unordered_set<int>& breakpoints, size_t maxSteps) {
    program_ = &program;
    stack_.clear();
    frames_.clear();
    heapObjects_.clear();
    heapArrays_.clear();
    stdinTokens_.clear();
    stdinIdx_ = 0;
    breakpoints_ = breakpoints;
    profile_.clear();
    maxSteps_ = maxSteps;
    steps_ = 0;
    halted_ = false;
    pausedAtBreakpoint_ = false;
    returnValue_ = 0;

    std::istringstream sin(stdinData);
    std::string tok;
    while (sin >> tok) {
        stdinTokens_.push_back(tok);
    }

    if (program.mainFunctionIndex < 0 ||
        static_cast<size_t>(program.mainFunctionIndex) >= program.functions.size()) {
        throw VMRuntimeError("No 'main' entry point found.", 1, "E0401");
    }

    const auto& mainFn = program.functions[program.mainFunctionIndex];
    frames_.push_back(CallFrame{
        program.mainFunctionIndex,
        0,
        std::vector<VMValue>(mainFn.localCount, VMValue::makeInt(0)),
        -1
    });
    recordCall(mainFn.name);
}

int VirtualMachine::execute(const BytecodeProgram& program, std::ostream& out,
                            const std::string& stdinData) {
    start(program, stdinData, {}, 500000);
    while (!halted_) {
        stepInstruction(out, false, false);
    }
    return returnValue_;
}

void VirtualMachine::runUntilPause(std::ostream& out) {
    bool first = true;
    while (!halted_) {
        bool cont = stepInstruction(out, first && pausedAtBreakpoint_, true);
        first = false;
        if (!cont) break;
    }
}

bool VirtualMachine::stepLine(std::ostream& out) {
    if (halted_ || frames_.empty()) return false;
    int startLine = currentLine();
    size_t startDepth = frames_.size();
    bool first = true;
    while (!halted_) {
        bool cont = stepInstruction(out, first && pausedAtBreakpoint_, !first);
        first = false;
        if (!cont) break;
        if (frames_.size() <= startDepth && currentLine() != startLine) {
            break;
        }
    }
    return !halted_;
}

bool VirtualMachine::stepInstruction(std::ostream& out, bool ignoreBreakpoint, bool stopAtBreakpoints) {
    if (halted_ || frames_.empty() || !program_) {
        halted_ = true;
        return false;
    }

    if (steps_ >= maxSteps_) {
        throw VMRuntimeError("Execution halted after " + std::to_string(maxSteps_) +
                             " ops (possible infinite loop)", currentLine(), "E0403");
    }

    CallFrame& frame = frames_.back();
    const auto& fn = program_->functions[frame.funcIndex];

    if (frame.ip >= fn.code.size()) {
        frames_.pop_back();
        if (frames_.empty()) {
            halted_ = true;
            returnValue_ = 0;
            return false;
        }
        stack_.push_back(VMValue::makeInt(0));
        return true;
    }

    const Instruction& inst = fn.code[frame.ip];
    if (stopAtBreakpoints && !ignoreBreakpoint && inst.line > 0 &&
        breakpoints_.count(inst.line) && frame.lastBpLine != inst.line) {
        pausedAtBreakpoint_ = true;
        frame.lastBpLine = inst.line;
        return false;
    }
    pausedAtBreakpoint_ = false;
    if (inst.line != frame.lastBpLine) {
        frame.lastBpLine = -1;
    }

    frame.ip++;
    steps_++;
    recordOp(fn.name);

    switch (inst.op) {
        case OpCode::PUSH_INT:
            stack_.push_back(VMValue::makeInt(inst.operand));
            break;

        case OpCode::PUSH_DOUBLE:
            stack_.push_back(VMValue::makeDouble(program_->doublePool[inst.operand]));
            break;

        case OpCode::PUSH_BOOL:
            stack_.push_back(VMValue::makeBool(inst.operand != 0));
            break;

        case OpCode::PUSH_STR:
            stack_.push_back(VMValue::makeString(program_->stringPool[inst.operand]));
            break;

        case OpCode::LOAD_LOCAL:
            stack_.push_back(frame.locals[inst.operand]);
            break;

        case OpCode::STORE_LOCAL:
            frame.locals[inst.operand] = pop(inst.line);
            break;

        case OpCode::DUP: {
            if (stack_.empty()) throw VMRuntimeError("Stack underflow on DUP.", inst.line, "E0400");
            stack_.push_back(stack_.back());
            break;
        }

        case OpCode::SWAP: {
            if (stack_.size() < 2) throw VMRuntimeError("Stack underflow on SWAP.", inst.line, "E0400");
            std::swap(stack_[stack_.size() - 1], stack_[stack_.size() - 2]);
            break;
        }

        case OpCode::ADD: {
            VMValue rhs = pop(inst.line);
            VMValue lhs = pop(inst.line);
            if (lhs.kind == VMValue::Kind::STRING || rhs.kind == VMValue::Kind::STRING) {
                stack_.push_back(VMValue::makeString(formatValue(lhs) + formatValue(rhs)));
            } else if (lhs.kind == VMValue::Kind::DOUBLE || rhs.kind == VMValue::Kind::DOUBLE) {
                stack_.push_back(VMValue::makeDouble(lhs.asDouble() + rhs.asDouble()));
            } else {
                stack_.push_back(VMValue::makeInt(lhs.asInt() + rhs.asInt()));
            }
            break;
        }
        case OpCode::SUB: {
            VMValue rhs = pop(inst.line);
            VMValue lhs = pop(inst.line);
            if (lhs.kind == VMValue::Kind::DOUBLE || rhs.kind == VMValue::Kind::DOUBLE) {
                stack_.push_back(VMValue::makeDouble(lhs.asDouble() - rhs.asDouble()));
            } else {
                stack_.push_back(VMValue::makeInt(lhs.asInt() - rhs.asInt()));
            }
            break;
        }
        case OpCode::MUL: {
            VMValue rhs = pop(inst.line);
            VMValue lhs = pop(inst.line);
            if (lhs.kind == VMValue::Kind::DOUBLE || rhs.kind == VMValue::Kind::DOUBLE) {
                stack_.push_back(VMValue::makeDouble(lhs.asDouble() * rhs.asDouble()));
            } else {
                stack_.push_back(VMValue::makeInt(lhs.asInt() * rhs.asInt()));
            }
            break;
        }
        case OpCode::DIV: {
            VMValue rhs = pop(inst.line);
            VMValue lhs = pop(inst.line);
            if (lhs.kind == VMValue::Kind::DOUBLE || rhs.kind == VMValue::Kind::DOUBLE) {
                double r = rhs.asDouble();
                if (r == 0.0) throw VMRuntimeError("Division by zero.", inst.line, "E0404");
                stack_.push_back(VMValue::makeDouble(lhs.asDouble() / r));
            } else {
                int r = rhs.asInt();
                if (r == 0) throw VMRuntimeError("Division by zero.", inst.line, "E0404");
                stack_.push_back(VMValue::makeInt(lhs.asInt() / r));
            }
            break;
        }
        case OpCode::MOD: {
            VMValue rhs = pop(inst.line);
            VMValue lhs = pop(inst.line);
            int r = rhs.asInt();
            if (r == 0) throw VMRuntimeError("Modulo by zero.", inst.line, "E0404");
            stack_.push_back(VMValue::makeInt(lhs.asInt() % r));
            break;
        }
        case OpCode::NEG: {
            VMValue v = pop(inst.line);
            if (v.kind == VMValue::Kind::DOUBLE) stack_.push_back(VMValue::makeDouble(-v.doubleVal));
            else stack_.push_back(VMValue::makeInt(-v.asInt()));
            break;
        }
        case OpCode::NOT: {
            VMValue v = pop(inst.line);
            stack_.push_back(VMValue::makeBool(!v.isTruth()));
            break;
        }
        case OpCode::TO_BOOL: {
            VMValue v = pop(inst.line);
            stack_.push_back(VMValue::makeBool(v.isTruth()));
            break;
        }
        case OpCode::EQ: {
            VMValue rhs = pop(inst.line);
            VMValue lhs = pop(inst.line);
            bool eq = false;
            if (lhs.kind == VMValue::Kind::STRING && rhs.kind == VMValue::Kind::STRING) {
                eq = (lhs.strVal == rhs.strVal);
            } else if (lhs.kind == VMValue::Kind::DOUBLE || rhs.kind == VMValue::Kind::DOUBLE) {
                eq = (lhs.asDouble() == rhs.asDouble());
            } else {
                eq = (lhs.asInt() == rhs.asInt());
            }
            stack_.push_back(VMValue::makeBool(eq));
            break;
        }
        case OpCode::NEQ: {
            VMValue rhs = pop(inst.line);
            VMValue lhs = pop(inst.line);
            bool eq = false;
            if (lhs.kind == VMValue::Kind::STRING && rhs.kind == VMValue::Kind::STRING) {
                eq = (lhs.strVal == rhs.strVal);
            } else if (lhs.kind == VMValue::Kind::DOUBLE || rhs.kind == VMValue::Kind::DOUBLE) {
                eq = (lhs.asDouble() == rhs.asDouble());
            } else {
                eq = (lhs.asInt() == rhs.asInt());
            }
            stack_.push_back(VMValue::makeBool(!eq));
            break;
        }
        case OpCode::LT: {
            VMValue rhs = pop(inst.line);
            VMValue lhs = pop(inst.line);
            bool res = (lhs.kind == VMValue::Kind::DOUBLE || rhs.kind == VMValue::Kind::DOUBLE)
                ? (lhs.asDouble() < rhs.asDouble())
                : (lhs.asInt() < rhs.asInt());
            stack_.push_back(VMValue::makeBool(res));
            break;
        }
        case OpCode::GT: {
            VMValue rhs = pop(inst.line);
            VMValue lhs = pop(inst.line);
            bool res = (lhs.kind == VMValue::Kind::DOUBLE || rhs.kind == VMValue::Kind::DOUBLE)
                ? (lhs.asDouble() > rhs.asDouble())
                : (lhs.asInt() > rhs.asInt());
            stack_.push_back(VMValue::makeBool(res));
            break;
        }
        case OpCode::LE: {
            VMValue rhs = pop(inst.line);
            VMValue lhs = pop(inst.line);
            bool res = (lhs.kind == VMValue::Kind::DOUBLE || rhs.kind == VMValue::Kind::DOUBLE)
                ? (lhs.asDouble() <= rhs.asDouble())
                : (lhs.asInt() <= rhs.asInt());
            stack_.push_back(VMValue::makeBool(res));
            break;
        }
        case OpCode::GE: {
            VMValue rhs = pop(inst.line);
            VMValue lhs = pop(inst.line);
            bool res = (lhs.kind == VMValue::Kind::DOUBLE || rhs.kind == VMValue::Kind::DOUBLE)
                ? (lhs.asDouble() >= rhs.asDouble())
                : (lhs.asInt() >= rhs.asInt());
            stack_.push_back(VMValue::makeBool(res));
            break;
        }
        case OpCode::JUMP:
            frame.ip = static_cast<size_t>(inst.operand);
            break;

        case OpCode::JUMP_IF_FALSE: {
            VMValue cond = pop(inst.line);
            if (!cond.isTruth()) frame.ip = static_cast<size_t>(inst.operand);
            break;
        }
        case OpCode::JUMP_IF_TRUE: {
            VMValue cond = pop(inst.line);
            if (cond.isTruth()) frame.ip = static_cast<size_t>(inst.operand);
            break;
        }
        case OpCode::CALL: {
            if (frames_.size() >= MAX_CALL_DEPTH) {
                throw VMRuntimeError("Call stack overflow (max depth exceeded).", inst.line, "E0402");
            }
            const auto& callee = program_->functions[inst.operand];
            CallFrame newFrame;
            newFrame.funcIndex = inst.operand;
            newFrame.ip = 0;
            newFrame.locals.assign(callee.localCount, VMValue::makeInt(0));
            for (int i = callee.paramCount - 1; i >= 0; --i) {
                newFrame.locals[i] = pop(inst.line);
            }
            recordCall(callee.name);
            frames_.push_back(std::move(newFrame));
            break;
        }
        case OpCode::CALL_VIRTUAL: {
            if (frames_.size() >= MAX_CALL_DEPTH) {
                throw VMRuntimeError("Call stack overflow (max depth exceeded).", inst.line, "E0402");
            }
            VMValue objRef = pop(inst.line);
            int objId = objRef.intVal;
            if (objRef.kind != VMValue::Kind::OBJ_REF || objId < 0 ||
                static_cast<size_t>(objId) >= heapObjects_.size()) {
                throw VMRuntimeError("Null or invalid object reference.", inst.line, "E0400");
            }
            int classId = heapObjects_[objId].classId;
            int fnIdx = program_->classes[classId].vtable[inst.operand];
            if (fnIdx < 0) {
                throw VMRuntimeError("Method not implemented on object.", inst.line, "E0400");
            }
            const auto& callee = program_->functions[fnIdx];
            CallFrame newFrame;
            newFrame.funcIndex = fnIdx;
            newFrame.ip = 0;
            newFrame.locals.assign(callee.localCount, VMValue::makeInt(0));
            for (int i = callee.paramCount - 1; i >= 1; --i) {
                newFrame.locals[i] = pop(inst.line);
            }
            newFrame.locals[0] = objRef; // `this`
            recordCall(callee.name);
            frames_.push_back(std::move(newFrame));
            break;
        }
        case OpCode::RET: {
            VMValue retVal = stack_.empty() ? VMValue::makeInt(0) : pop(inst.line);
            frames_.pop_back();
            if (frames_.empty()) {
                halted_ = true;
                returnValue_ = retVal.asInt();
                return false;
            }
            stack_.push_back(std::move(retVal));
            break;
        }
        case OpCode::PRINT: {
            VMValue val = pop(inst.line);
            out << formatValue(val) << "\n";
            break;
        }
        case OpCode::PRINT_RAW: {
            VMValue val = pop(inst.line);
            out << formatValue(val);
            break;
        }
        case OpCode::PRINT_STR: {
            VMValue strId = pop(inst.line);
            out << program_->stringPool[strId.asInt()];
            break;
        }
        case OpCode::PRINT_NL: {
            out << "\n";
            break;
        }
        case OpCode::READ_CIN: {
            if (stdinIdx_ >= stdinTokens_.size()) {
                throw VMRuntimeError("cin >> expected input, but stdin buffer is empty",
                                     inst.line, "E0407", 1,
                                     "Provide space-separated input values in stdin");
            }
            std::string raw = stdinTokens_[stdinIdx_++];
            DataType dt = static_cast<DataType>(inst.operand);
            if (dt == DataType::INT) {
                char* endp = nullptr;
                long v = std::strtol(raw.c_str(), &endp, 10);
                if (endp == raw.c_str() || *endp != '\0') {
                    throw VMRuntimeError("cin expected int, got '" + raw + "'", inst.line, "E0408");
                }
                stack_.push_back(VMValue::makeInt(static_cast<int>(v)));
            } else if (dt == DataType::DOUBLE) {
                char* endp = nullptr;
                double v = std::strtod(raw.c_str(), &endp);
                if (endp == raw.c_str() || *endp != '\0') {
                    throw VMRuntimeError("cin expected double, got '" + raw + "'", inst.line, "E0408");
                }
                stack_.push_back(VMValue::makeDouble(v));
            } else if (dt == DataType::BOOL) {
                stack_.push_back(VMValue::makeBool(raw == "1" || raw == "true"));
            } else {
                stack_.push_back(VMValue::makeString(raw));
            }
            break;
        }
        case OpCode::NEW_OBJECT: {
            const auto& meta = program_->classes[inst.operand];
            int objId = static_cast<int>(heapObjects_.size());
            std::vector<VMValue> fields;
            fields.reserve(meta.fieldCount);
            for (int i = 0; i < meta.fieldCount; ++i) {
                if (static_cast<size_t>(i) < meta.fieldTypes.size()) {
                    fields.push_back(defaultValForType(meta.fieldTypes[i]));
                } else {
                    fields.push_back(VMValue::makeInt(0));
                }
            }
            heapObjects_.push_back(HeapObject{inst.operand, std::move(fields)});
            stack_.push_back(VMValue::makeObj(objId));
            break;
        }
        case OpCode::GET_FIELD: {
            VMValue objRef = pop(inst.line);
            int objId = objRef.intVal;
            if (objRef.kind != VMValue::Kind::OBJ_REF || objId < 0 ||
                static_cast<size_t>(objId) >= heapObjects_.size()) {
                throw VMRuntimeError("Null or invalid object reference.", inst.line, "E0400");
            }
            stack_.push_back(heapObjects_[objId].fields[inst.operand]);
            break;
        }
        case OpCode::SET_FIELD: {
            VMValue val = pop(inst.line);
            VMValue objRef = pop(inst.line);
            int objId = objRef.intVal;
            if (objRef.kind != VMValue::Kind::OBJ_REF || objId < 0 ||
                static_cast<size_t>(objId) >= heapObjects_.size()) {
                throw VMRuntimeError("Null or invalid object reference.", inst.line, "E0400");
            }
            heapObjects_[objId].fields[inst.operand] = std::move(val);
            break;
        }
        case OpCode::NEW_ARRAY_LIST: {
            int count = inst.operand;
            std::vector<VMValue> elems(static_cast<size_t>(count));
            for (int i = count - 1; i >= 0; --i) {
                elems[static_cast<size_t>(i)] = pop(inst.line);
            }
            int arrId = static_cast<int>(heapArrays_.size());
            heapArrays_.push_back(HeapArray{DataType::INT, std::move(elems)});
            stack_.push_back(VMValue::makeArr(arrId));
            break;
        }
        case OpCode::NEW_ARRAY_FILL: {
            int sz = pop(inst.line).asInt();
            if (sz < 0 || sz > 100000) {
                throw VMRuntimeError("Invalid array size " + std::to_string(sz), inst.line, "E0405");
            }
            DataType et = static_cast<DataType>(inst.operand);
            VMValue def = defaultValForType(TypeRef{et, "", nullptr});
            int arrId = static_cast<int>(heapArrays_.size());
            heapArrays_.push_back(HeapArray{et, std::vector<VMValue>(static_cast<size_t>(sz), def)});
            stack_.push_back(VMValue::makeArr(arrId));
            break;
        }
        case OpCode::ARR_GET: {
            int idx = pop(inst.line).asInt();
            VMValue arrRef = pop(inst.line);
            int arrId = arrRef.intVal;
            if (arrRef.kind != VMValue::Kind::ARR_REF || arrId < 0 ||
                static_cast<size_t>(arrId) >= heapArrays_.size()) {
                throw VMRuntimeError("Invalid array reference.", inst.line, "E0400");
            }
            const auto& elems = heapArrays_[arrId].elements;
            if (idx < 0 || static_cast<size_t>(idx) >= elems.size()) {
                throw VMRuntimeError("Array index " + std::to_string(idx) +
                                     " out of bounds (len=" + std::to_string(elems.size()) + ")",
                                     inst.line, "E0406");
            }
            stack_.push_back(elems[static_cast<size_t>(idx)]);
            break;
        }
        case OpCode::ARR_SET: {
            VMValue val = pop(inst.line);
            int idx = pop(inst.line).asInt();
            VMValue arrRef = pop(inst.line);
            int arrId = arrRef.intVal;
            if (arrRef.kind != VMValue::Kind::ARR_REF || arrId < 0 ||
                static_cast<size_t>(arrId) >= heapArrays_.size()) {
                throw VMRuntimeError("Invalid array reference.", inst.line, "E0400");
            }
            auto& elems = heapArrays_[arrId].elements;
            if (idx < 0 || static_cast<size_t>(idx) >= elems.size()) {
                throw VMRuntimeError("Array index " + std::to_string(idx) +
                                     " out of bounds (len=" + std::to_string(elems.size()) + ")",
                                     inst.line, "E0406");
            }
            elems[static_cast<size_t>(idx)] = std::move(val);
            break;
        }
        case OpCode::LEN: {
            VMValue v = pop(inst.line);
            if (v.kind == VMValue::Kind::STRING) {
                stack_.push_back(VMValue::makeInt(static_cast<int>(v.strVal.size())));
            } else if (v.kind == VMValue::Kind::ARR_REF && v.intVal >= 0 &&
                       static_cast<size_t>(v.intVal) < heapArrays_.size()) {
                stack_.push_back(VMValue::makeInt(static_cast<int>(heapArrays_[v.intVal].elements.size())));
            } else {
                throw VMRuntimeError("Cannot get length of non-array/string value.", inst.line, "E0400");
            }
            break;
        }
        case OpCode::POP:
            if (!stack_.empty()) stack_.pop_back();
            break;

        case OpCode::HALT:
            halted_ = true;
            return false;
    }

    return !halted_;
}

void VirtualMachine::dumpProfile(std::ostream& out) const {
    out << "=== Execution Profiler ===\n";
    out << "Total VM Steps: " << steps_ << "\n";
    for (const auto& kv : profile_) {
        out << "  " << std::left << std::setw(24) << kv.first
            << " calls=" << std::setw(6) << kv.second.calls
            << " ops=" << kv.second.ops << "\n";
    }
}
