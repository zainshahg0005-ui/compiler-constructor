#include "codegen.h"
#include <unordered_set>

void CodeGenerator::pushScope() {
    localScopes_.emplace_back();
    localTypes_.emplace_back();
}

void CodeGenerator::popScope() {
    localScopes_.pop_back();
    localTypes_.pop_back();
}

int CodeGenerator::declareLocal(const std::string& name, const TypeRef& type) {
    int slot = nextLocalSlot_++;
    localScopes_.back()[name] = slot;
    localTypes_.back()[name] = type;
    if (static_cast<int>(currentLocalNames_.size()) <= slot) {
        currentLocalNames_.resize(slot + 1);
    }
    currentLocalNames_[slot] = name;
    return slot;
}

int CodeGenerator::resolveLocal(const std::string& name) const {
    for (int i = static_cast<int>(localScopes_.size()) - 1; i >= 0; --i) {
        auto it = localScopes_[i].find(name);
        if (it != localScopes_[i].end()) return it->second;
    }
    return -1;
}

TypeRef CodeGenerator::resolveLocalType(const std::string& name) const {
    for (int i = static_cast<int>(localTypes_.size()) - 1; i >= 0; --i) {
        auto it = localTypes_[i].find(name);
        if (it != localTypes_[i].end()) return it->second;
    }
    return TypeRef::makeInt();
}

bool CodeGenerator::hasLocal(const std::string& name) const {
    return resolveLocal(name) >= 0;
}

TypeRef CodeGenerator::inferExprType(const Expr* expr) const {
    if (!expr) return TypeRef::makeInt();
    if (expr->inferredType.kind != DataType::VOID) return expr->inferredType;
    if (dynamic_cast<const DoubleLiteralExpr*>(expr)) return TypeRef::makeDouble();
    if (dynamic_cast<const BoolLiteralExpr*>(expr)) return TypeRef::makeBool();
    if (dynamic_cast<const StringLiteralExpr*>(expr)) return TypeRef::makeString();
    if (dynamic_cast<const ThisExpr*>(expr)) return TypeRef::makeClass(currentClass_);
    if (const auto* var = dynamic_cast<const VarExpr*>(expr)) {
        if (hasLocal(var->name)) return resolveLocalType(var->name);
        if (!currentClass_.empty()) {
            auto cit = classes_.find(currentClass_);
            if (cit != classes_.end()) {
                auto fit = cit->second.fieldTypes.find(var->name);
                if (fit != cit->second.fieldTypes.end()) return fit->second;
            }
        }
    }
    if (const auto* mem = dynamic_cast<const MemberAccessExpr*>(expr)) {
        TypeRef ot = inferExprType(mem->object.get());
        if (ot.kind == DataType::CLASS) {
            auto cit = classes_.find(ot.className);
            if (cit != classes_.end()) {
                auto fit = cit->second.fieldTypes.find(mem->member);
                if (fit != cit->second.fieldTypes.end()) return fit->second;
            }
        }
    }
    return TypeRef::makeInt();
}

int CodeGenerator::getOrCreateMethodId(const std::string& methodName, BytecodeProgram& prog) {
    auto it = methodIds_.find(methodName);
    if (it != methodIds_.end()) return it->second;
    int id = static_cast<int>(prog.methodNames.size());
    prog.methodNames.push_back(methodName);
    methodIds_[methodName] = id;
    return id;
}

int CodeGenerator::internString(const std::string& str, BytecodeProgram& prog) {
    auto it = stringIndices_.find(str);
    if (it != stringIndices_.end()) return it->second;
    int id = static_cast<int>(prog.stringPool.size());
    prog.stringPool.push_back(str);
    stringIndices_[str] = id;
    return id;
}

int CodeGenerator::internDouble(double val, BytecodeProgram& prog) {
    int id = static_cast<int>(prog.doublePool.size());
    prog.doublePool.push_back(val);
    return id;
}

int CodeGenerator::emit(CompiledFunction& fn, OpCode op, int operand, int line) {
    int idx = static_cast<int>(fn.code.size());
    fn.code.push_back(Instruction{op, operand, line});
    return idx;
}

void CodeGenerator::emitDefaultValue(CompiledFunction& fn, const TypeRef& type, BytecodeProgram& prog, int line) {
    if (type.kind == DataType::DOUBLE) {
        emit(fn, OpCode::PUSH_DOUBLE, internDouble(0.0, prog), line);
    } else if (type.kind == DataType::BOOL) {
        emit(fn, OpCode::PUSH_BOOL, 0, line);
    } else if (type.kind == DataType::STRING) {
        emit(fn, OpCode::PUSH_STR, internString("", prog), line);
    } else {
        emit(fn, OpCode::PUSH_INT, 0, line);
    }
}

void CodeGenerator::patchJump(CompiledFunction& fn, int jumpIndex, int target) {
    fn.code[jumpIndex].operand = target;
}

void CodeGenerator::patchLoopJumps(CompiledFunction& fn, const LoopContext& ctx,
                                   int continueTarget, int breakTarget) {
    for (int j : ctx.continueJumps) patchJump(fn, j, continueTarget);
    for (int j : ctx.breakJumps) patchJump(fn, j, breakTarget);
}

void CodeGenerator::compileArgsWithDefaults(const std::vector<ExprPtr>& args,
                                            const std::vector<Param>* paramDefs,
                                            CompiledFunction& fn, BytecodeProgram& prog) {
    for (const auto& a : args) {
        compileExpr(a.get(), fn, prog);
    }
    if (paramDefs && args.size() < paramDefs->size()) {
        for (size_t i = args.size(); i < paramDefs->size(); ++i) {
            if ((*paramDefs)[i].defaultVal) {
                compileExpr((*paramDefs)[i].defaultVal.get(), fn, prog);
            }
        }
    }
}

void CodeGenerator::buildClassMetadata(const Program& program, BytecodeProgram& prog) {
    for (const auto& cls : program.classes) {
        for (const auto& m : cls->methods) {
            if (!m->isConstructor) getOrCreateMethodId(m->name, prog);
        }
    }

    std::unordered_set<std::string> built;
    auto buildCls = [&](auto& rec, const std::string& name) -> void {
        if (built.count(name)) return;
        const ClassDecl* decl = nullptr;
        for (const auto& c : program.classes) {
            if (c->name == name) { decl = c.get(); break; }
        }
        if (!decl) return;
        if (!decl->baseClass.empty()) rec(rec, decl->baseClass);

        CodegenClassInfo info;
        info.name = decl->name;
        info.baseClass = decl->baseClass;
        info.classId = static_cast<int>(prog.classes.size());

        ClassMetadata meta;
        meta.name = decl->name;
        meta.vtable.assign(prog.methodNames.size(), -1);

        if (!decl->baseClass.empty()) {
            const CodegenClassInfo& baseInfo = this->classes_[decl->baseClass];
            const ClassMetadata& baseMeta = prog.classes[baseInfo.classId];
            info.fieldCount = baseInfo.fieldCount;
            info.fieldOffsets = baseInfo.fieldOffsets;
            info.fieldTypes = baseInfo.fieldTypes;
            info.orderedFieldTypes = baseInfo.orderedFieldTypes;
            info.orderedFieldNames = baseInfo.orderedFieldNames;
            meta.vtable = baseMeta.vtable;
        }

        for (const auto& f : decl->fields) {
            info.fieldOffsets[f.name] = info.fieldCount++;
            info.fieldTypes[f.name] = f.type;
            info.orderedFieldTypes.push_back(f.type);
            info.orderedFieldNames.push_back(f.name);
        }
        meta.fieldCount = info.fieldCount;
        meta.fieldTypes = info.orderedFieldTypes;
        meta.fieldNames = info.orderedFieldNames;

        for (const auto& m : decl->methods) {
            std::string fullName = decl->name + "::" + m->name;
            int fnIdx = static_cast<int>(prog.functions.size());
            CompiledFunction cfn;
            cfn.name = fullName;
            cfn.paramCount = static_cast<int>(m->params.size()) + 1; // +1 for `this`
            cfn.localCount = 0;
            prog.functions.push_back(std::move(cfn));
            this->functionIndices_[fullName] = fnIdx;
            this->functionParams_[fullName] = &m->params;

            if (m->isConstructor) {
                info.ctorFuncIndex = fnIdx;
                info.ctorParams = &m->params;
            } else {
                int mid = this->getOrCreateMethodId(m->name, prog);
                meta.vtable[mid] = fnIdx;
            }
        }

        prog.classes.push_back(std::move(meta));
        this->classes_[decl->name] = std::move(info);
        built.insert(name);
    };

    for (const auto& cls : program.classes) {
        buildCls(buildCls, cls->name);
    }
}

BytecodeProgram CodeGenerator::generate(const Program& program) {
    BytecodeProgram prog;
    functionIndices_.clear();
    functionParams_.clear();
    classes_.clear();
    methodIds_.clear();
    stringIndices_.clear();

    buildClassMetadata(program, prog);

    for (const auto& fn : program.functions) {
        int idx = static_cast<int>(prog.functions.size());
        functionIndices_[fn->name] = idx;
        functionParams_[fn->name] = &fn->params;
        if (fn->name == "main") prog.mainFunctionIndex = idx;

        CompiledFunction cfn;
        cfn.name = fn->name;
        cfn.paramCount = static_cast<int>(fn->params.size());
        cfn.localCount = 0;
        prog.functions.push_back(std::move(cfn));
    }

    for (const auto& cls : program.classes) {
        currentClass_ = cls->name;
        for (const auto& m : cls->methods) {
            int fnIdx = functionIndices_[cls->name + "::" + m->name];
            compileFunction(*m, prog.functions[fnIdx], prog);
        }
        currentClass_.clear();
    }

    for (const auto& fn : program.functions) {
        int fnIdx = functionIndices_[fn->name];
        compileFunction(*fn, prog.functions[fnIdx], prog);
    }

    return prog;
}

void CodeGenerator::compileFunction(const FunctionDecl& decl, CompiledFunction& outFn, BytecodeProgram& prog) {
    localScopes_.clear();
    localTypes_.clear();
    currentLocalNames_.clear();
    loopStack_.clear();
    breakOnlyStack_.clear();
    breakScopeKinds_.clear();
    nextLocalSlot_ = 0;

    pushScope();
    if (decl.isMethod) {
        declareLocal("this", TypeRef::makeClass(decl.ownerClass));
    }
    for (const auto& p : decl.params) {
        declareLocal(p.name, p.type);
    }

    if (decl.body) {
        compileBlock(*decl.body, outFn, prog, false);
    }

    if (outFn.code.empty() || outFn.code.back().op != OpCode::RET) {
        emitDefaultValue(outFn, decl.returnType, prog, decl.line);
        emit(outFn, OpCode::RET, 0, decl.line);
    }

    popScope();
    outFn.localCount = nextLocalSlot_;
    outFn.localNames = currentLocalNames_;
}

void CodeGenerator::compileBlock(const BlockStmt& block, CompiledFunction& fn,
                                 BytecodeProgram& prog, bool createNewScope) {
    if (createNewScope) pushScope();
    for (const auto& stmt : block.statements) {
        compileStmt(stmt.get(), fn, prog);
    }
    if (createNewScope) popScope();
}

void CodeGenerator::compileStmt(const Stmt* stmt, CompiledFunction& fn, BytecodeProgram& prog) {
    if (!stmt) return;

    if (const auto* block = dynamic_cast<const BlockStmt*>(stmt)) {
        compileBlock(*block, fn, prog, true);
    } else if (const auto* decl = dynamic_cast<const VarDeclStmt*>(stmt)) {
        int slot = declareLocal(decl->name, decl->type);
        if (decl->type.kind == DataType::CLASS) {
            const CodegenClassInfo& cinfo = classes_.at(decl->type.className);
            emit(fn, OpCode::NEW_OBJECT, cinfo.classId, decl->line);
            emit(fn, OpCode::STORE_LOCAL, slot, decl->line);
            if (cinfo.ctorFuncIndex >= 0) {
                emit(fn, OpCode::LOAD_LOCAL, slot, decl->line);
                compileArgsWithDefaults(decl->ctorArgs, cinfo.ctorParams, fn, prog);
                emit(fn, OpCode::CALL, cinfo.ctorFuncIndex, decl->line);
                emit(fn, OpCode::POP, 0, decl->line);
            }
        } else if (decl->initializer) {
            compileExpr(decl->initializer.get(), fn, prog);
            emit(fn, OpCode::STORE_LOCAL, slot, decl->line);
        } else {
            emitDefaultValue(fn, decl->type, prog, decl->line);
            emit(fn, OpCode::STORE_LOCAL, slot, decl->line);
        }
    } else if (const auto* adecl = dynamic_cast<const ArrayDeclStmt*>(stmt)) {
        int slot = declareLocal(adecl->name, adecl->type);
        if (adecl->hasInitList) {
            for (const auto& el : adecl->elements) {
                compileExpr(el.get(), fn, prog);
            }
            emit(fn, OpCode::NEW_ARRAY_LIST, static_cast<int>(adecl->elements.size()), adecl->line);
        } else {
            compileExpr(adecl->sizeExpr.get(), fn, prog);
            emit(fn, OpCode::NEW_ARRAY_FILL, static_cast<int>(adecl->elemType.kind), adecl->line);
        }
        emit(fn, OpCode::STORE_LOCAL, slot, adecl->line);
    } else if (const auto* assign = dynamic_cast<const AssignStmt*>(stmt)) {
        if (hasLocal(assign->name)) {
            compileExpr(assign->value.get(), fn, prog);
            emit(fn, OpCode::STORE_LOCAL, resolveLocal(assign->name), assign->line);
        } else if (!currentClass_.empty()) {
            const CodegenClassInfo& cinfo = classes_.at(currentClass_);
            int fieldOffset = cinfo.fieldOffsets.at(assign->name);
            emit(fn, OpCode::LOAD_LOCAL, resolveLocal("this"), assign->line);
            compileExpr(assign->value.get(), fn, prog);
            emit(fn, OpCode::SET_FIELD, fieldOffset, assign->line);
        }
    } else if (const auto* mAssign = dynamic_cast<const MemberAssignStmt*>(stmt)) {
        TypeRef ot = inferExprType(mAssign->object.get());
        int fieldOffset = classes_.at(ot.className).fieldOffsets.at(mAssign->member);
        compileExpr(mAssign->object.get(), fn, prog);
        compileExpr(mAssign->value.get(), fn, prog);
        emit(fn, OpCode::SET_FIELD, fieldOffset, mAssign->line);
    } else if (const auto* iAssign = dynamic_cast<const IndexAssignStmt*>(stmt)) {
        compileExpr(iAssign->array.get(), fn, prog);
        compileExpr(iAssign->index.get(), fn, prog);
        compileExpr(iAssign->value.get(), fn, prog);
        emit(fn, OpCode::ARR_SET, 0, iAssign->line);
    } else if (const auto* ifStmt = dynamic_cast<const IfStmt*>(stmt)) {
        compileExpr(ifStmt->condition.get(), fn, prog);
        int jumpFalse = emit(fn, OpCode::JUMP_IF_FALSE, 0, ifStmt->line);
        compileStmt(ifStmt->thenBranch.get(), fn, prog);
        if (ifStmt->elseBranch) {
            int jumpEnd = emit(fn, OpCode::JUMP, 0, ifStmt->line);
            patchJump(fn, jumpFalse, static_cast<int>(fn.code.size()));
            compileStmt(ifStmt->elseBranch.get(), fn, prog);
            patchJump(fn, jumpEnd, static_cast<int>(fn.code.size()));
        } else {
            patchJump(fn, jumpFalse, static_cast<int>(fn.code.size()));
        }
    } else if (const auto* whileStmt = dynamic_cast<const WhileStmt*>(stmt)) {
        int condTarget = static_cast<int>(fn.code.size());
        compileExpr(whileStmt->condition.get(), fn, prog);
        int exitJump = emit(fn, OpCode::JUMP_IF_FALSE, 0, whileStmt->line);

        loopStack_.emplace_back();
        breakScopeKinds_.push_back(BreakScopeKind::LOOP);
        compileStmt(whileStmt->body.get(), fn, prog);
        breakScopeKinds_.pop_back();
        emit(fn, OpCode::JUMP, condTarget, whileStmt->line);

        int breakTarget = static_cast<int>(fn.code.size());
        patchJump(fn, exitJump, breakTarget);
        LoopContext ctx = std::move(loopStack_.back());
        loopStack_.pop_back();
        patchLoopJumps(fn, ctx, condTarget, breakTarget);
    } else if (const auto* doStmt = dynamic_cast<const DoWhileStmt*>(stmt)) {
        int bodyTarget = static_cast<int>(fn.code.size());
        loopStack_.emplace_back();
        breakScopeKinds_.push_back(BreakScopeKind::LOOP);
        compileStmt(doStmt->body.get(), fn, prog);
        breakScopeKinds_.pop_back();

        int condTarget = static_cast<int>(fn.code.size());
        compileExpr(doStmt->condition.get(), fn, prog);
        emit(fn, OpCode::JUMP_IF_TRUE, bodyTarget, doStmt->line);

        int breakTarget = static_cast<int>(fn.code.size());
        LoopContext ctx = std::move(loopStack_.back());
        loopStack_.pop_back();
        patchLoopJumps(fn, ctx, condTarget, breakTarget);
    } else if (const auto* forStmt = dynamic_cast<const ForStmt*>(stmt)) {
        pushScope();
        if (forStmt->init) compileStmt(forStmt->init.get(), fn, prog);

        int condTarget = static_cast<int>(fn.code.size());
        int exitJump = -1;
        if (forStmt->condition) {
            compileExpr(forStmt->condition.get(), fn, prog);
            exitJump = emit(fn, OpCode::JUMP_IF_FALSE, 0, forStmt->line);
        }

        loopStack_.emplace_back();
        breakScopeKinds_.push_back(BreakScopeKind::LOOP);
        compileStmt(forStmt->body.get(), fn, prog);
        breakScopeKinds_.pop_back();

        int incTarget = static_cast<int>(fn.code.size());
        if (forStmt->increment) compileStmt(forStmt->increment.get(), fn, prog);
        emit(fn, OpCode::JUMP, condTarget, forStmt->line);

        int breakTarget = static_cast<int>(fn.code.size());
        if (exitJump >= 0) patchJump(fn, exitJump, breakTarget);

        LoopContext ctx = std::move(loopStack_.back());
        loopStack_.pop_back();
        patchLoopJumps(fn, ctx, incTarget, breakTarget);
        popScope();
    } else if (const auto* swStmt = dynamic_cast<const SwitchStmt*>(stmt)) {
        compileExpr(swStmt->discriminant.get(), fn, prog);
        int discSlot = declareLocal("__switch_disc_" + std::to_string(nextLocalSlot_), TypeRef::makeInt());
        emit(fn, OpCode::STORE_LOCAL, discSlot, swStmt->line);

        std::vector<int> caseJumps(swStmt->cases.size(), -1);
        for (size_t i = 0; i < swStmt->cases.size(); ++i) {
            emit(fn, OpCode::LOAD_LOCAL, discSlot, swStmt->cases[i].line);
            compileExpr(swStmt->cases[i].test.get(), fn, prog);
            emit(fn, OpCode::EQ, 0, swStmt->cases[i].line);
            caseJumps[i] = emit(fn, OpCode::JUMP_IF_TRUE, 0, swStmt->cases[i].line);
        }
        int defJump = emit(fn, OpCode::JUMP, 0, swStmt->line);

        breakOnlyStack_.emplace_back();
        breakScopeKinds_.push_back(BreakScopeKind::SWITCH);
        for (size_t i = 0; i < swStmt->cases.size(); ++i) {
            patchJump(fn, caseJumps[i], static_cast<int>(fn.code.size()));
            pushScope();
            for (const auto& s : swStmt->cases[i].stmts) {
                compileStmt(s.get(), fn, prog);
            }
            popScope();
        }
        patchJump(fn, defJump, static_cast<int>(fn.code.size()));
        if (swStmt->hasDefault) {
            pushScope();
            for (const auto& s : swStmt->defaultStmts) {
                compileStmt(s.get(), fn, prog);
            }
            popScope();
        }

        int endTarget = static_cast<int>(fn.code.size());
        for (int j : breakOnlyStack_.back()) patchJump(fn, j, endTarget);
        breakScopeKinds_.pop_back();
        breakOnlyStack_.pop_back();
    } else if (const auto* brk = dynamic_cast<const BreakStmt*>(stmt)) {
        int jb = emit(fn, OpCode::JUMP, 0, brk->line);
        if (!breakScopeKinds_.empty() && breakScopeKinds_.back() == BreakScopeKind::SWITCH && !breakOnlyStack_.empty()) {
            breakOnlyStack_.back().push_back(jb);
        } else if (!loopStack_.empty()) {
            loopStack_.back().breakJumps.push_back(jb);
        }
    } else if (const auto* cont = dynamic_cast<const ContinueStmt*>(stmt)) {
        if (!loopStack_.empty()) {
            int j = emit(fn, OpCode::JUMP, 0, cont->line);
            loopStack_.back().continueJumps.push_back(j);
        }
    } else if (const auto* ret = dynamic_cast<const ReturnStmt*>(stmt)) {
        if (ret->value) {
            compileExpr(ret->value.get(), fn, prog);
        } else {
            emit(fn, OpCode::PUSH_INT, 0, ret->line);
        }
        emit(fn, OpCode::RET, 0, ret->line);
    } else if (const auto* pr = dynamic_cast<const PrintStmt*>(stmt)) {
        compileExpr(pr->value.get(), fn, prog);
        emit(fn, OpCode::PRINT, 0, pr->line);
    } else if (const auto* coutStmt = dynamic_cast<const CoutStmt*>(stmt)) {
        for (const auto& item : coutStmt->items) {
            if (!item) {
                emit(fn, OpCode::PRINT_NL, 0, coutStmt->line);
            } else {
                compileExpr(item.get(), fn, prog);
                emit(fn, OpCode::PRINT_RAW, 0, coutStmt->line);
            }
        }
    } else if (const auto* cinStmt = dynamic_cast<const CinStmt*>(stmt)) {
        for (const auto& t : cinStmt->targets) {
            if (hasLocal(t.name)) {
                TypeRef vt = resolveLocalType(t.name);
                emit(fn, OpCode::READ_CIN, static_cast<int>(vt.kind), t.line);
                emit(fn, OpCode::STORE_LOCAL, resolveLocal(t.name), t.line);
            } else if (!currentClass_.empty()) {
                const CodegenClassInfo& cinfo = classes_.at(currentClass_);
                int fieldOffset = cinfo.fieldOffsets.at(t.name);
                TypeRef vt = cinfo.fieldTypes.at(t.name);
                emit(fn, OpCode::LOAD_LOCAL, resolveLocal("this"), t.line);
                emit(fn, OpCode::READ_CIN, static_cast<int>(vt.kind), t.line);
                emit(fn, OpCode::SET_FIELD, fieldOffset, t.line);
            }
        }
    } else if (const auto* exprStmt = dynamic_cast<const ExprStmt*>(stmt)) {
        compileExpr(exprStmt->expr.get(), fn, prog);
        emit(fn, OpCode::POP, 0, exprStmt->line);
    }
}

void CodeGenerator::compileExpr(const Expr* expr, CompiledFunction& fn, BytecodeProgram& prog) {
    if (!expr) return;

    if (const auto* intLit = dynamic_cast<const IntLiteralExpr*>(expr)) {
        emit(fn, OpCode::PUSH_INT, intLit->value, intLit->line);
    } else if (const auto* dblLit = dynamic_cast<const DoubleLiteralExpr*>(expr)) {
        emit(fn, OpCode::PUSH_DOUBLE, internDouble(dblLit->value, prog), dblLit->line);
    } else if (const auto* boolLit = dynamic_cast<const BoolLiteralExpr*>(expr)) {
        emit(fn, OpCode::PUSH_BOOL, boolLit->value ? 1 : 0, boolLit->line);
    } else if (const auto* strLit = dynamic_cast<const StringLiteralExpr*>(expr)) {
        emit(fn, OpCode::PUSH_STR, internString(strLit->value, prog), strLit->line);
    } else if (const auto* thisExpr = dynamic_cast<const ThisExpr*>(expr)) {
        emit(fn, OpCode::LOAD_LOCAL, resolveLocal("this"), thisExpr->line);
    } else if (const auto* var = dynamic_cast<const VarExpr*>(expr)) {
        if (hasLocal(var->name)) {
            emit(fn, OpCode::LOAD_LOCAL, resolveLocal(var->name), var->line);
        } else {
            int fieldOffset = classes_.at(currentClass_).fieldOffsets.at(var->name);
            emit(fn, OpCode::LOAD_LOCAL, resolveLocal("this"), var->line);
            emit(fn, OpCode::GET_FIELD, fieldOffset, var->line);
        }
    } else if (const auto* unary = dynamic_cast<const UnaryExpr*>(expr)) {
        compileExpr(unary->operand.get(), fn, prog);
        if (unary->op == "-") emit(fn, OpCode::NEG, 0, unary->line);
        else if (unary->op == "!") emit(fn, OpCode::NOT, 0, unary->line);
    } else if (const auto* upd = dynamic_cast<const UpdateExpr*>(expr)) {
        OpCode arithOp = (upd->op == "++") ? OpCode::ADD : OpCode::SUB;
        if (const auto* var = dynamic_cast<const VarExpr*>(upd->target.get())) {
            if (hasLocal(var->name)) {
                int slot = resolveLocal(var->name);
                emit(fn, OpCode::LOAD_LOCAL, slot, upd->line);
                if (!upd->isPrefix) emit(fn, OpCode::DUP, 0, upd->line);
                emit(fn, OpCode::PUSH_INT, 1, upd->line);
                emit(fn, arithOp, 0, upd->line);
                if (upd->isPrefix) emit(fn, OpCode::DUP, 0, upd->line);
                emit(fn, OpCode::STORE_LOCAL, slot, upd->line);
            } else {
                int fieldOffset = classes_.at(currentClass_).fieldOffsets.at(var->name);
                int thisSlot = resolveLocal("this");
                emit(fn, OpCode::LOAD_LOCAL, thisSlot, upd->line);
                emit(fn, OpCode::GET_FIELD, fieldOffset, upd->line);
                int tmpOld = declareLocal("__upd_old_" + std::to_string(nextLocalSlot_), TypeRef::makeInt());
                emit(fn, OpCode::STORE_LOCAL, tmpOld, upd->line);
                emit(fn, OpCode::LOAD_LOCAL, tmpOld, upd->line);
                emit(fn, OpCode::PUSH_INT, 1, upd->line);
                emit(fn, arithOp, 0, upd->line);
                int tmpNew = declareLocal("__upd_new_" + std::to_string(nextLocalSlot_), TypeRef::makeInt());
                emit(fn, OpCode::STORE_LOCAL, tmpNew, upd->line);
                emit(fn, OpCode::LOAD_LOCAL, thisSlot, upd->line);
                emit(fn, OpCode::LOAD_LOCAL, tmpNew, upd->line);
                emit(fn, OpCode::SET_FIELD, fieldOffset, upd->line);
                emit(fn, OpCode::LOAD_LOCAL, upd->isPrefix ? tmpNew : tmpOld, upd->line);
            }
        } else if (const auto* mem = dynamic_cast<const MemberAccessExpr*>(upd->target.get())) {
            TypeRef ot = inferExprType(mem->object.get());
            int fieldOffset = classes_.at(ot.className).fieldOffsets.at(mem->member);
            compileExpr(mem->object.get(), fn, prog);
            int objSlot = declareLocal("__upd_obj_" + std::to_string(nextLocalSlot_), ot);
            emit(fn, OpCode::STORE_LOCAL, objSlot, upd->line);
            emit(fn, OpCode::LOAD_LOCAL, objSlot, upd->line);
            emit(fn, OpCode::GET_FIELD, fieldOffset, upd->line);
            int oldSlot = declareLocal("__upd_old_" + std::to_string(nextLocalSlot_), TypeRef::makeInt());
            emit(fn, OpCode::STORE_LOCAL, oldSlot, upd->line);
            emit(fn, OpCode::LOAD_LOCAL, oldSlot, upd->line);
            emit(fn, OpCode::PUSH_INT, 1, upd->line);
            emit(fn, arithOp, 0, upd->line);
            int newSlot = declareLocal("__upd_new_" + std::to_string(nextLocalSlot_), TypeRef::makeInt());
            emit(fn, OpCode::STORE_LOCAL, newSlot, upd->line);
            emit(fn, OpCode::LOAD_LOCAL, objSlot, upd->line);
            emit(fn, OpCode::LOAD_LOCAL, newSlot, upd->line);
            emit(fn, OpCode::SET_FIELD, fieldOffset, upd->line);
            emit(fn, OpCode::LOAD_LOCAL, upd->isPrefix ? newSlot : oldSlot, upd->line);
        } else if (const auto* idx = dynamic_cast<const IndexExpr*>(upd->target.get())) {
            compileExpr(idx->array.get(), fn, prog);
            int arrSlot = declareLocal("__upd_arr_" + std::to_string(nextLocalSlot_), TypeRef::makeInt());
            emit(fn, OpCode::STORE_LOCAL, arrSlot, upd->line);
            compileExpr(idx->index.get(), fn, prog);
            int idxSlot = declareLocal("__upd_idx_" + std::to_string(nextLocalSlot_), TypeRef::makeInt());
            emit(fn, OpCode::STORE_LOCAL, idxSlot, upd->line);
            emit(fn, OpCode::LOAD_LOCAL, arrSlot, upd->line);
            emit(fn, OpCode::LOAD_LOCAL, idxSlot, upd->line);
            emit(fn, OpCode::ARR_GET, 0, upd->line);
            int oldSlot = declareLocal("__upd_old_" + std::to_string(nextLocalSlot_), TypeRef::makeInt());
            emit(fn, OpCode::STORE_LOCAL, oldSlot, upd->line);
            emit(fn, OpCode::LOAD_LOCAL, oldSlot, upd->line);
            emit(fn, OpCode::PUSH_INT, 1, upd->line);
            emit(fn, arithOp, 0, upd->line);
            int newSlot = declareLocal("__upd_new_" + std::to_string(nextLocalSlot_), TypeRef::makeInt());
            emit(fn, OpCode::STORE_LOCAL, newSlot, upd->line);
            emit(fn, OpCode::LOAD_LOCAL, arrSlot, upd->line);
            emit(fn, OpCode::LOAD_LOCAL, idxSlot, upd->line);
            emit(fn, OpCode::LOAD_LOCAL, newSlot, upd->line);
            emit(fn, OpCode::ARR_SET, 0, upd->line);
            emit(fn, OpCode::LOAD_LOCAL, upd->isPrefix ? newSlot : oldSlot, upd->line);
        }
    } else if (const auto* tern = dynamic_cast<const TernaryExpr*>(expr)) {
        compileExpr(tern->condition.get(), fn, prog);
        int jFalse = emit(fn, OpCode::JUMP_IF_FALSE, 0, tern->line);
        compileExpr(tern->thenExpr.get(), fn, prog);
        int jEnd = emit(fn, OpCode::JUMP, 0, tern->line);
        patchJump(fn, jFalse, static_cast<int>(fn.code.size()));
        compileExpr(tern->elseExpr.get(), fn, prog);
        patchJump(fn, jEnd, static_cast<int>(fn.code.size()));
    } else if (const auto* bin = dynamic_cast<const BinaryExpr*>(expr)) {
        if (bin->op == "&&") {
            compileExpr(bin->left.get(), fn, prog);
            int jFalse = emit(fn, OpCode::JUMP_IF_FALSE, 0, bin->line);
            compileExpr(bin->right.get(), fn, prog);
            emit(fn, OpCode::TO_BOOL, 0, bin->line);
            int jEnd = emit(fn, OpCode::JUMP, 0, bin->line);
            patchJump(fn, jFalse, static_cast<int>(fn.code.size()));
            emit(fn, OpCode::PUSH_BOOL, 0, bin->line);
            patchJump(fn, jEnd, static_cast<int>(fn.code.size()));
            return;
        }
        if (bin->op == "||") {
            compileExpr(bin->left.get(), fn, prog);
            int jTrue = emit(fn, OpCode::JUMP_IF_TRUE, 0, bin->line);
            compileExpr(bin->right.get(), fn, prog);
            emit(fn, OpCode::TO_BOOL, 0, bin->line);
            int jEnd = emit(fn, OpCode::JUMP, 0, bin->line);
            patchJump(fn, jTrue, static_cast<int>(fn.code.size()));
            emit(fn, OpCode::PUSH_BOOL, 1, bin->line);
            patchJump(fn, jEnd, static_cast<int>(fn.code.size()));
            return;
        }

        compileExpr(bin->left.get(), fn, prog);
        compileExpr(bin->right.get(), fn, prog);
        if (bin->op == "+") emit(fn, OpCode::ADD, 0, bin->line);
        else if (bin->op == "-") emit(fn, OpCode::SUB, 0, bin->line);
        else if (bin->op == "*") emit(fn, OpCode::MUL, 0, bin->line);
        else if (bin->op == "/") emit(fn, OpCode::DIV, 0, bin->line);
        else if (bin->op == "%") emit(fn, OpCode::MOD, 0, bin->line);
        else if (bin->op == "==") emit(fn, OpCode::EQ, 0, bin->line);
        else if (bin->op == "!=") emit(fn, OpCode::NEQ, 0, bin->line);
        else if (bin->op == "<") emit(fn, OpCode::LT, 0, bin->line);
        else if (bin->op == ">") emit(fn, OpCode::GT, 0, bin->line);
        else if (bin->op == "<=") emit(fn, OpCode::LE, 0, bin->line);
        else if (bin->op == ">=") emit(fn, OpCode::GE, 0, bin->line);
    } else if (const auto* idx = dynamic_cast<const IndexExpr*>(expr)) {
        compileExpr(idx->array.get(), fn, prog);
        compileExpr(idx->index.get(), fn, prog);
        emit(fn, OpCode::ARR_GET, 0, idx->line);
    } else if (const auto* call = dynamic_cast<const CallExpr*>(expr)) {
        if (!currentClass_.empty()) {
            auto mit = methodIds_.find(call->callee);
            if (mit != methodIds_.end()) {
                const CodegenClassInfo& cinfo = classes_.at(currentClass_);
                int fnIdx = prog.classes[cinfo.classId].vtable[mit->second];
                if (fnIdx >= 0) {
                    const std::string& mFull = prog.functions[fnIdx].name;
                    const std::vector<Param>* pDefs = functionParams_[mFull];
                    compileArgsWithDefaults(call->args, pDefs, fn, prog);
                    emit(fn, OpCode::LOAD_LOCAL, resolveLocal("this"), call->line);
                    emit(fn, OpCode::CALL_VIRTUAL, mit->second, call->line);
                    return;
                }
            }
        }
        int fnIdx = functionIndices_.at(call->callee);
        const std::vector<Param>* pDefs = functionParams_[call->callee];
        compileArgsWithDefaults(call->args, pDefs, fn, prog);
        emit(fn, OpCode::CALL, fnIdx, call->line);
    } else if (const auto* mem = dynamic_cast<const MemberAccessExpr*>(expr)) {
        TypeRef ot = inferExprType(mem->object.get());
        int fieldOffset = classes_.at(ot.className).fieldOffsets.at(mem->member);
        compileExpr(mem->object.get(), fn, prog);
        emit(fn, OpCode::GET_FIELD, fieldOffset, mem->line);
    } else if (const auto* mcall = dynamic_cast<const MethodCallExpr*>(expr)) {
        TypeRef ot = inferExprType(mcall->object.get());
        if ((ot.kind == DataType::ARRAY || ot.kind == DataType::STRING) &&
            (mcall->method == "size" || mcall->method == "length")) {
            compileExpr(mcall->object.get(), fn, prog);
            emit(fn, OpCode::LEN, 0, mcall->line);
            return;
        }
        int methodId = methodIds_.at(mcall->method);
        const CodegenClassInfo& cinfo = classes_.at(ot.className);
        int fnIdx = prog.classes[cinfo.classId].vtable[methodId];
        const std::vector<Param>* pDefs = (fnIdx >= 0) ? functionParams_[prog.functions[fnIdx].name] : nullptr;
        compileArgsWithDefaults(mcall->args, pDefs, fn, prog);
        compileExpr(mcall->object.get(), fn, prog);
        emit(fn, OpCode::CALL_VIRTUAL, methodId, mcall->line);
    }
}
