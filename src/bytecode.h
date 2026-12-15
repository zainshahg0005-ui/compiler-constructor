#ifndef BYTECODE_H
#define BYTECODE_H

#include "ast.h"
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

struct VMValue {
    enum class Kind {
        INT,
        DOUBLE,
        BOOL,
        STRING,
        OBJ_REF,
        ARR_REF
    };

    Kind kind = Kind::INT;
    int intVal = 0;
    double doubleVal = 0.0;
    bool boolVal = false;
    std::string strVal;

    static VMValue makeInt(int v) {
        VMValue r; r.kind = Kind::INT; r.intVal = v; return r;
    }
    static VMValue makeDouble(double v) {
        VMValue r; r.kind = Kind::DOUBLE; r.doubleVal = v; return r;
    }
    static VMValue makeBool(bool v) {
        VMValue r; r.kind = Kind::BOOL; r.boolVal = v; return r;
    }
    static VMValue makeString(const std::string& s) {
        VMValue r; r.kind = Kind::STRING; r.strVal = s; return r;
    }
    static VMValue makeObj(int id) {
        VMValue r; r.kind = Kind::OBJ_REF; r.intVal = id; return r;
    }
    static VMValue makeArr(int id) {
        VMValue r; r.kind = Kind::ARR_REF; r.intVal = id; return r;
    }

    bool isTruth() const {
        switch (kind) {
            case Kind::INT: return intVal != 0;
            case Kind::DOUBLE: return doubleVal != 0.0;
            case Kind::BOOL: return boolVal;
            case Kind::STRING: return !strVal.empty();
            case Kind::OBJ_REF:
            case Kind::ARR_REF: return intVal >= 0;
        }
        return false;
    }

    int asInt() const {
        if (kind == Kind::INT) return intVal;
        if (kind == Kind::DOUBLE) return static_cast<int>(doubleVal);
        if (kind == Kind::BOOL) return boolVal ? 1 : 0;
        return intVal;
    }

    double asDouble() const {
        if (kind == Kind::DOUBLE) return doubleVal;
        if (kind == Kind::INT) return static_cast<double>(intVal);
        if (kind == Kind::BOOL) return boolVal ? 1.0 : 0.0;
        return 0.0;
    }

    std::string toString() const {
        switch (kind) {
            case Kind::INT: return std::to_string(intVal);
            case Kind::BOOL: return boolVal ? "1" : "0";
            case Kind::DOUBLE: {
                std::ostringstream oss;
                oss << std::fixed << std::setprecision(6) << doubleVal;
                std::string s = oss.str();
                size_t dot = s.find('.');
                if (dot != std::string::npos) {
                    while (!s.empty() && s.back() == '0') s.pop_back();
                    if (!s.empty() && s.back() == '.') s.pop_back();
                }
                if (s == "-0") s = "0";
                return s;
            }
            case Kind::STRING: return strVal;
            case Kind::OBJ_REF: return "<obj#" + std::to_string(intVal) + ">";
            case Kind::ARR_REF: return "<arr#" + std::to_string(intVal) + ">";
        }
        return "";
    }
};

enum class OpCode {
    PUSH_INT,
    PUSH_DOUBLE,
    PUSH_BOOL,
    PUSH_STR,
    LOAD_LOCAL,
    STORE_LOCAL,
    DUP,
    SWAP,
    ADD,
    SUB,
    MUL,
    DIV,
    MOD,
    NEG,
    NOT,
    TO_BOOL,
    EQ,
    NEQ,
    LT,
    GT,
    LE,
    GE,
    JUMP,
    JUMP_IF_FALSE,
    JUMP_IF_TRUE,
    CALL,
    CALL_VIRTUAL,
    RET,
    PRINT,
    PRINT_RAW,
    PRINT_STR,
    PRINT_NL,
    READ_CIN,
    NEW_OBJECT,
    GET_FIELD,
    SET_FIELD,
    NEW_ARRAY_LIST,
    NEW_ARRAY_FILL,
    ARR_GET,
    ARR_SET,
    LEN,
    POP,
    HALT
};

struct Instruction {
    OpCode op;
    int operand;
    int line;
};

struct CompiledFunction {
    std::string name;
    int paramCount;
    int localCount;
    std::vector<std::string> localNames;
    std::vector<Instruction> code;
};

struct ClassMetadata {
    std::string name;
    int fieldCount = 0;
    std::vector<TypeRef> fieldTypes;
    std::vector<std::string> fieldNames;
    std::vector<int> vtable; // indexed by methodId -> function index (-1 if absent)
};

struct BytecodeProgram {
    std::vector<CompiledFunction> functions;
    std::vector<ClassMetadata> classes;
    std::vector<std::string> methodNames;
    std::vector<std::string> stringPool;
    std::vector<double> doublePool;
    int mainFunctionIndex = -1;

    void dump(std::ostream& out = std::cout) const {
        out << "=== Bytecode IR ===\n";
        for (size_t c = 0; c < classes.size(); ++c) {
            out << "class " << classes[c].name << " (id=" << c
                << ", fields=" << classes[c].fieldCount << ")\n";
        }
        for (size_t f = 0; f < functions.size(); ++f) {
            const auto& fn = functions[f];
            out << "fn " << fn.name << " (index=" << f
                << ", params=" << fn.paramCount
                << ", locals=" << fn.localCount << "):\n";
            for (size_t ip = 0; ip < fn.code.size(); ++ip) {
                const auto& inst = fn.code[ip];
                out << "  " << std::right << std::setw(4) << std::setfill('0') << ip << std::setfill(' ')
                    << "  ";
                switch (inst.op) {
                    case OpCode::PUSH_INT:       out << "PUSH_INT " << inst.operand; break;
                    case OpCode::PUSH_DOUBLE:    out << "PUSH_DOUBLE " << doublePool[inst.operand]; break;
                    case OpCode::PUSH_BOOL:      out << "PUSH_BOOL " << (inst.operand ? "true" : "false"); break;
                    case OpCode::PUSH_STR:       out << "PUSH_STR \"" << stringPool[inst.operand] << "\""; break;
                    case OpCode::LOAD_LOCAL:     out << "LOAD_LOCAL #" << inst.operand; break;
                    case OpCode::STORE_LOCAL:    out << "STORE_LOCAL #" << inst.operand; break;
                    case OpCode::DUP:            out << "DUP"; break;
                    case OpCode::SWAP:           out << "SWAP"; break;
                    case OpCode::ADD:            out << "ADD"; break;
                    case OpCode::SUB:            out << "SUB"; break;
                    case OpCode::MUL:            out << "MUL"; break;
                    case OpCode::DIV:            out << "DIV"; break;
                    case OpCode::MOD:            out << "MOD"; break;
                    case OpCode::NEG:            out << "NEG"; break;
                    case OpCode::NOT:            out << "NOT"; break;
                    case OpCode::TO_BOOL:        out << "TO_BOOL"; break;
                    case OpCode::EQ:             out << "EQ"; break;
                    case OpCode::NEQ:            out << "NEQ"; break;
                    case OpCode::LT:             out << "LT"; break;
                    case OpCode::GT:             out << "GT"; break;
                    case OpCode::LE:             out << "LE"; break;
                    case OpCode::GE:             out << "GE"; break;
                    case OpCode::JUMP:           out << "JUMP -> " << inst.operand; break;
                    case OpCode::JUMP_IF_FALSE:  out << "JUMP_IF_FALSE -> " << inst.operand; break;
                    case OpCode::JUMP_IF_TRUE:   out << "JUMP_IF_TRUE -> " << inst.operand; break;
                    case OpCode::CALL:           out << "CALL " << functions[inst.operand].name; break;
                    case OpCode::CALL_VIRTUAL:   out << "CALL_VIRTUAL " << methodNames[inst.operand]; break;
                    case OpCode::RET:            out << "RET"; break;
                    case OpCode::PRINT:          out << "PRINT"; break;
                    case OpCode::PRINT_RAW:      out << "PRINT_RAW"; break;
                    case OpCode::PRINT_STR:      out << "PRINT_STR"; break;
                    case OpCode::PRINT_NL:       out << "PRINT_NL"; break;
                    case OpCode::READ_CIN:       out << "READ_CIN type=" << inst.operand; break;
                    case OpCode::NEW_OBJECT:     out << "NEW_OBJECT " << classes[inst.operand].name; break;
                    case OpCode::GET_FIELD:      out << "GET_FIELD #" << inst.operand; break;
                    case OpCode::SET_FIELD:      out << "SET_FIELD #" << inst.operand; break;
                    case OpCode::NEW_ARRAY_LIST: out << "NEW_ARRAY_LIST count=" << inst.operand; break;
                    case OpCode::NEW_ARRAY_FILL: out << "NEW_ARRAY_FILL type=" << inst.operand; break;
                    case OpCode::ARR_GET:        out << "ARR_GET"; break;
                    case OpCode::ARR_SET:        out << "ARR_SET"; break;
                    case OpCode::LEN:            out << "LEN"; break;
                    case OpCode::POP:            out << "POP"; break;
                    case OpCode::HALT:           out << "HALT"; break;
                }
                out << "\n";
            }
        }
    }
};

#endif // BYTECODE_H
