#include "cfg_ir.h"
#include <iomanip>
#include <sstream>
#include <unordered_set>

BasicBlock* CfgIrGenerator::curBB() {
    if (!curFn_ || curBBLabel_.empty()) return nullptr;
    auto it = curFn_->blocks.find(curBBLabel_);
    return (it != curFn_->blocks.end()) ? &it->second : nullptr;
}

std::string CfgIrGenerator::newTemp() {
    tempId_++;
    return "%t" + std::to_string(tempId_);
}

std::string CfgIrGenerator::newBlock(const std::string& prefix) {
    blockId_++;
    std::string label = prefix + "." + std::to_string(blockId_);
    BasicBlock bb;
    bb.label = label;
    curFn_->blocks[label] = bb;
    curFn_->blockOrder.push_back(label);
    return label;
}

void CfgIrGenerator::switchTo(const std::string& label) {
    curBBLabel_ = label;
}

void CfgIrGenerator::emit(const CfgOp& op) {
    BasicBlock* bb = curBB();
    if (!bb || bb->terminator.present) return;
    bb->ops.push_back(op);
}

void CfgIrGenerator::terminate(const CfgTerminator& term) {
    BasicBlock* bb = curBB();
    if (!bb || bb->terminator.present) return;
    bb->terminator = term;
    bb->terminator.present = true;
}

void CfgIrGenerator::pushScope() {
    scopes_.emplace_back();
}

void CfgIrGenerator::popScope() {
    if (!scopes_.empty()) scopes_.pop_back();
}

std::string CfgIrGenerator::declareSlot(const std::string& name, const TypeRef& type) {
    int cnt = slotCounts_[name];
    slotCounts_[name] = cnt + 1;
    std::string slot = (cnt == 0) ? ("$" + name) : ("$" + name + "_" + std::to_string(cnt));
    scopes_.back()[name] = SlotEntry{slot, type};
    return slot;
}

const CfgIrGenerator::SlotEntry* CfgIrGenerator::lookupSlot(const std::string& name) const {
    for (int i = static_cast<int>(scopes_.size()) - 1; i >= 0; --i) {
        auto it = scopes_[i].find(name);
        if (it != scopes_[i].end()) return &it->second;
    }
    return nullptr;
}

CfgProgram CfgIrGenerator::generate(const Program& program) {
    classes_.clear();
    classOrder_.clear();
    functions_.clear();
    functionOrder_.clear();
    fnParamDefs_.clear();

    std::unordered_map<std::string, const ClassDecl*> clsMap;
    for (const auto& c : program.classes) clsMap[c->name] = c.get();
    std::unordered_set<std::string> built;

    auto buildClass = [&](auto& self, const std::string& name) -> CfgClassMeta {
        if (built.count(name)) return classes_[name];
        const ClassDecl* decl = clsMap[name];
        CfgClassMeta meta;
        meta.name = decl->name;
        meta.baseClass = decl->baseClass;
        if (!decl->baseClass.empty()) {
            CfgClassMeta base = self(self, decl->baseClass);
            meta.fields = base.fields;
            meta.fieldTypes = base.fieldTypes;
            meta.vtable = base.vtable;
        }
        for (const auto& f : decl->fields) {
            meta.fields.push_back(f.name);
            meta.fieldTypes[f.name] = f.type;
        }
        for (const auto& m : decl->methods) {
            std::string fullName = decl->name + "::" + m->name;
            if (m->isConstructor) {
                meta.ctorName = fullName;
                meta.ctorParams = &m->params;
            } else {
                meta.vtable[m->name] = fullName;
                fnParamDefs_[fullName] = &m->params;
            }
        }
        classes_[name] = meta;
        classOrder_.push_back(name);
        built.insert(name);
        return meta;
    };

    for (const auto& c : program.classes) buildClass(buildClass, c->name);
    for (const auto& fn : program.functions) fnParamDefs_[fn->name] = &fn->params;

    for (const auto& c : program.classes) {
        for (const auto& m : c->methods) {
            compileFn(*m, c->name + "::" + m->name, c->name);
        }
    }
    for (const auto& fn : program.functions) {
        compileFn(*fn, fn->name, "");
    }

    CfgProgram prog;
    prog.classes = classes_;
    prog.classOrder = classOrder_;
    prog.functions = functions_;
    prog.functionOrder = functionOrder_;
    return prog;
}

void CfgIrGenerator::compileFn(const FunctionDecl& fn, const std::string& fullName, const std::string& ownerClass) {
    CfgFunction cfgFn;
    cfgFn.name = fullName;
    cfgFn.returnType = fn.returnType;
    cfgFn.ownerClass = ownerClass;
    cfgFn.isConstructor = fn.isConstructor;
    BasicBlock entry;
    entry.label = "entry";
    cfgFn.blocks["entry"] = entry;
    cfgFn.blockOrder.push_back("entry");

    functions_[fullName] = cfgFn;
    functionOrder_.push_back(fullName);

    curFn_ = &functions_[fullName];
    curBBLabel_ = "entry";
    curOwner_ = ownerClass;
    scopes_.clear();
    slotCounts_.clear();
    tempId_ = 0;
    blockId_ = 0;
    loopStack_.clear();
    breakStack_.clear();

    pushScope();
    if (!ownerClass.empty()) {
        curFn_->params.push_back(declareSlot("this", TypeRef::makeClass(ownerClass)));
    }
    for (const auto& p : fn.params) {
        curFn_->params.push_back(declareSlot(p.name, p.type));
    }

    if (fn.body) {
        for (const auto& s : fn.body->statements) {
            compileStmt(s.get());
        }
    }

    if (curBB() && !curBB()->terminator.present) {
        if (fn.returnType.kind == DataType::VOID || fn.isConstructor) {
            CfgTerminator term;
            term.kind = "ret";
            term.line = fn.line;
            terminate(term);
        } else {
            std::string z = newTemp();
            CfgOp c;
            c.op = "const";
            c.dest = z;
            c.vtype = typeRefToString(fn.returnType);
            c.intVal = 0;
            c.doubleVal = 0.0;
            c.boolVal = false;
            c.line = fn.line;
            emit(c);

            CfgTerminator term;
            term.kind = "ret";
            term.src = z;
            term.line = fn.line;
            terminate(term);
        }
    }
    popScope();
}

std::vector<std::string> CfgIrGenerator::fillDefaultArgs(const std::vector<Param>* paramDefs,
                                                         const std::vector<ExprPtr>& argExprs) {
    std::vector<std::string> temps;
    for (const auto& a : argExprs) {
        temps.push_back(compileExpr(a.get()));
    }
    if (paramDefs && temps.size() < paramDefs->size()) {
        for (size_t i = temps.size(); i < paramDefs->size(); ++i) {
            if ((*paramDefs)[i].defaultVal) {
                temps.push_back(compileExpr((*paramDefs)[i].defaultVal.get()));
            }
        }
    }
    return temps;
}

void CfgIrGenerator::compileStmt(const Stmt* stmt) {
    if (!stmt || !curBB() || curBB()->terminator.present) return;

    if (const auto* block = dynamic_cast<const BlockStmt*>(stmt)) {
        pushScope();
        for (const auto& s : block->statements) compileStmt(s.get());
        popScope();
    } else if (const auto* decl = dynamic_cast<const VarDeclStmt*>(stmt)) {
        std::string slot = declareSlot(decl->name, decl->type);
        if (decl->type.kind == DataType::CLASS) {
            const CfgClassMeta& meta = classes_[decl->type.className];
            CfgOp alloc;
            alloc.op = "new_obj";
            alloc.dest = slot;
            alloc.cls = decl->type.className;
            alloc.line = decl->line;
            emit(alloc);
            if (!meta.ctorName.empty()) {
                std::vector<std::string> args = fillDefaultArgs(meta.ctorParams, decl->ctorArgs);
                std::vector<std::string> allArgs;
                allArgs.push_back(slot);
                allArgs.insert(allArgs.end(), args.begin(), args.end());
                CfgOp callOp;
                callOp.op = "call";
                callOp.callee = meta.ctorName;
                callOp.args = allArgs;
                callOp.line = decl->line;
                emit(callOp);
            }
        } else if (decl->initializer) {
            std::string val = compileExpr(decl->initializer.get());
            CfgOp mov;
            mov.op = "mov";
            mov.dest = slot;
            mov.src = val;
            mov.line = decl->line;
            emit(mov);
        } else {
            CfgOp c;
            c.op = "const";
            c.dest = slot;
            c.vtype = typeRefToString(decl->type);
            c.intVal = 0;
            c.doubleVal = 0.0;
            c.boolVal = false;
            c.strVal = "";
            c.line = decl->line;
            emit(c);
        }
    } else if (const auto* adecl = dynamic_cast<const ArrayDeclStmt*>(stmt)) {
        std::string slot = declareSlot(adecl->name, adecl->type);
        CfgOp op;
        op.op = "new_arr";
        op.dest = slot;
        op.elemKind = typeRefToString(adecl->elemType);
        if (adecl->hasInitList) {
            for (const auto& el : adecl->elements) {
                op.elemRegs.push_back(compileExpr(el.get()));
            }
        }
        if (adecl->sizeExpr) {
            op.sizeReg = compileExpr(adecl->sizeExpr.get());
        }
        op.line = adecl->line;
        emit(op);
    } else if (const auto* assign = dynamic_cast<const AssignStmt*>(stmt)) {
        std::string val = compileExpr(assign->value.get());
        const SlotEntry* loc = lookupSlot(assign->name);
        if (loc) {
            CfgOp mov;
            mov.op = "mov";
            mov.dest = loc->slot;
            mov.src = val;
            mov.line = assign->line;
            emit(mov);
        } else {
            const SlotEntry* thisSlot = lookupSlot("this");
            CfgOp sf;
            sf.op = "set_field";
            sf.obj = thisSlot ? thisSlot->slot : "$this";
            sf.field = assign->name;
            sf.src = val;
            sf.line = assign->line;
            emit(sf);
        }
    } else if (const auto* mAssign = dynamic_cast<const MemberAssignStmt*>(stmt)) {
        std::string obj = compileExpr(mAssign->object.get());
        std::string val = compileExpr(mAssign->value.get());
        CfgOp sf;
        sf.op = "set_field";
        sf.obj = obj;
        sf.field = mAssign->member;
        sf.src = val;
        sf.line = mAssign->line;
        emit(sf);
    } else if (const auto* iAssign = dynamic_cast<const IndexAssignStmt*>(stmt)) {
        std::string arr = compileExpr(iAssign->array.get());
        std::string idx = compileExpr(iAssign->index.get());
        std::string val = compileExpr(iAssign->value.get());
        CfgOp as;
        as.op = "arr_set";
        as.arr = arr;
        as.idx = idx;
        as.src = val;
        as.line = iAssign->line;
        emit(as);
    } else if (const auto* ifStmt = dynamic_cast<const IfStmt*>(stmt)) {
        std::string cond = compileExpr(ifStmt->condition.get());
        std::string thenLbl = newBlock("if.then");
        std::string elseLbl = ifStmt->elseBranch ? newBlock("if.else") : "";
        std::string mergeLbl = newBlock("if.end");
        CfgTerminator cbr;
        cbr.kind = "cbr";
        cbr.cond = cond;
        cbr.t = thenLbl;
        cbr.f = elseLbl.empty() ? mergeLbl : elseLbl;
        cbr.line = ifStmt->line;
        terminate(cbr);

        switchTo(thenLbl);
        compileStmt(ifStmt->thenBranch.get());
        CfgTerminator brEnd;
        brEnd.kind = "br";
        brEnd.target = mergeLbl;
        brEnd.line = ifStmt->line;
        terminate(brEnd);

        if (!elseLbl.empty()) {
            switchTo(elseLbl);
            compileStmt(ifStmt->elseBranch.get());
            terminate(brEnd);
        }
        switchTo(mergeLbl);
    } else if (const auto* whileStmt = dynamic_cast<const WhileStmt*>(stmt)) {
        std::string condLbl = newBlock("while.cond");
        std::string bodyLbl = newBlock("while.body");
        std::string endLbl = newBlock("while.end");
        CfgTerminator brCond{"br", condLbl, "", "", "", "", whileStmt->line, false};
        terminate(brCond);

        switchTo(condLbl);
        std::string cond = compileExpr(whileStmt->condition.get());
        CfgTerminator cbr{"cbr", "", cond, bodyLbl, endLbl, "", whileStmt->line, false};
        terminate(cbr);

        switchTo(bodyLbl);
        loopStack_.push_back(LoopCtx{condLbl, endLbl});
        breakStack_.push_back(endLbl);
        compileStmt(whileStmt->body.get());
        breakStack_.pop_back();
        loopStack_.pop_back();
        terminate(brCond);

        switchTo(endLbl);
    } else if (const auto* doStmt = dynamic_cast<const DoWhileStmt*>(stmt)) {
        std::string bodyLbl = newBlock("do.body");
        std::string condLbl = newBlock("do.cond");
        std::string endLbl = newBlock("do.end");
        CfgTerminator brBody{"br", bodyLbl, "", "", "", "", doStmt->line, false};
        terminate(brBody);

        switchTo(bodyLbl);
        loopStack_.push_back(LoopCtx{condLbl, endLbl});
        breakStack_.push_back(endLbl);
        compileStmt(doStmt->body.get());
        breakStack_.pop_back();
        loopStack_.pop_back();
        CfgTerminator brCond{"br", condLbl, "", "", "", "", doStmt->line, false};
        terminate(brCond);

        switchTo(condLbl);
        std::string cond = compileExpr(doStmt->condition.get());
        CfgTerminator cbr{"cbr", "", cond, bodyLbl, endLbl, "", doStmt->line, false};
        terminate(cbr);

        switchTo(endLbl);
    } else if (const auto* forStmt = dynamic_cast<const ForStmt*>(stmt)) {
        pushScope();
        if (forStmt->init) compileStmt(forStmt->init.get());
        std::string condLbl = newBlock("for.cond");
        std::string bodyLbl = newBlock("for.body");
        std::string incLbl = newBlock("for.inc");
        std::string endLbl = newBlock("for.end");
        CfgTerminator brCond{"br", condLbl, "", "", "", "", forStmt->line, false};
        terminate(brCond);

        switchTo(condLbl);
        if (forStmt->condition) {
            std::string cond = compileExpr(forStmt->condition.get());
            CfgTerminator cbr{"cbr", "", cond, bodyLbl, endLbl, "", forStmt->line, false};
            terminate(cbr);
        } else {
            CfgTerminator brBody{"br", bodyLbl, "", "", "", "", forStmt->line, false};
            terminate(brBody);
        }

        switchTo(bodyLbl);
        loopStack_.push_back(LoopCtx{incLbl, endLbl});
        breakStack_.push_back(endLbl);
        compileStmt(forStmt->body.get());
        breakStack_.pop_back();
        loopStack_.pop_back();
        CfgTerminator brInc{"br", incLbl, "", "", "", "", forStmt->line, false};
        terminate(brInc);

        switchTo(incLbl);
        if (forStmt->increment) compileStmt(forStmt->increment.get());
        terminate(brCond);

        switchTo(endLbl);
        popScope();
    } else if (const auto* swStmt = dynamic_cast<const SwitchStmt*>(stmt)) {
        std::string disc = compileExpr(swStmt->discriminant.get());
        std::string endLbl = newBlock("switch.end");
        std::vector<std::string> caseLbls;
        for (size_t i = 0; i < swStmt->cases.size(); ++i) {
            caseLbls.push_back(newBlock("switch.case" + std::to_string(i)));
        }
        std::string defLbl = swStmt->hasDefault ? newBlock("switch.default") : endLbl;

        for (size_t i = 0; i < swStmt->cases.size(); ++i) {
            const auto& c = swStmt->cases[i];
            std::string testReg = compileExpr(c.test.get());
            std::string cmpReg = newTemp();
            CfgOp cmp;
            cmp.op = "binop";
            cmp.dest = cmpReg;
            cmp.bop = "==";
            cmp.left = disc;
            cmp.right = testReg;
            cmp.line = c.line;
            emit(cmp);

            std::string nextCheckLbl = (i + 1 < swStmt->cases.size())
                ? newBlock("switch.cmp" + std::to_string(i + 1))
                : defLbl;
            CfgTerminator cbr{"cbr", "", cmpReg, caseLbls[i], nextCheckLbl, "", c.line, false};
            terminate(cbr);
            if (i + 1 < swStmt->cases.size()) switchTo(nextCheckLbl);
        }
        if (swStmt->cases.empty()) {
            CfgTerminator brDef{"br", defLbl, "", "", "", "", swStmt->line, false};
            terminate(brDef);
        }

        breakStack_.push_back(endLbl);
        for (size_t i = 0; i < swStmt->cases.size(); ++i) {
            switchTo(caseLbls[i]);
            pushScope();
            for (const auto& s : swStmt->cases[i].stmts) compileStmt(s.get());
            popScope();
            std::string fallthrough = (i + 1 < caseLbls.size()) ? caseLbls[i + 1] : defLbl;
            CfgTerminator brFall{"br", fallthrough, "", "", "", "", swStmt->cases[i].line, false};
            terminate(brFall);
        }
        if (swStmt->hasDefault) {
            switchTo(defLbl);
            pushScope();
            for (const auto& s : swStmt->defaultStmts) compileStmt(s.get());
            popScope();
            CfgTerminator brEnd{"br", endLbl, "", "", "", "", swStmt->defaultLine, false};
            terminate(brEnd);
        }
        breakStack_.pop_back();
        switchTo(endLbl);
    } else if (const auto* brk = dynamic_cast<const BreakStmt*>(stmt)) {
        if (!breakStack_.empty()) {
            CfgTerminator br{"br", breakStack_.back(), "", "", "", "", brk->line, false};
            terminate(br);
        }
    } else if (const auto* cont = dynamic_cast<const ContinueStmt*>(stmt)) {
        if (!loopStack_.empty()) {
            CfgTerminator br{"br", loopStack_.back().contLabel, "", "", "", "", cont->line, false};
            terminate(br);
        }
    } else if (const auto* ret = dynamic_cast<const ReturnStmt*>(stmt)) {
        std::string src = ret->value ? compileExpr(ret->value.get()) : "";
        CfgTerminator r{"ret", "", "", "", "", src, ret->line, false};
        terminate(r);
    } else if (const auto* pr = dynamic_cast<const PrintStmt*>(stmt)) {
        std::string v = compileExpr(pr->value.get());
        CfgOp op;
        op.op = "out";
        op.src = v;
        op.nl = true;
        op.line = pr->line;
        emit(op);
    } else if (const auto* coutStmt = dynamic_cast<const CoutStmt*>(stmt)) {
        for (const auto& item : coutStmt->items) {
            if (!item) {
                CfgOp op;
                op.op = "out_nl";
                op.line = coutStmt->line;
                emit(op);
            } else {
                std::string v = compileExpr(item.get());
                CfgOp op;
                op.op = "out";
                op.src = v;
                op.nl = false;
                op.line = coutStmt->line;
                emit(op);
            }
        }
    } else if (const auto* cinStmt = dynamic_cast<const CinStmt*>(stmt)) {
        for (const auto& t : cinStmt->targets) {
            const SlotEntry* loc = lookupSlot(t.name);
            if (loc) {
                CfgOp op;
                op.op = "in_read";
                op.dest = loc->slot;
                op.vtype = typeRefToString(loc->type);
                op.line = t.line;
                emit(op);
            } else {
                const SlotEntry* thisSlot = lookupSlot("this");
                std::string tmp = newTemp();
                std::string vt = "int";
                if (!curOwner_.empty()) {
                    auto fit = classes_[curOwner_].fieldTypes.find(t.name);
                    if (fit != classes_[curOwner_].fieldTypes.end()) vt = typeRefToString(fit->second);
                }
                CfgOp rd;
                rd.op = "in_read";
                rd.dest = tmp;
                rd.vtype = vt;
                rd.line = t.line;
                emit(rd);

                CfgOp sf;
                sf.op = "set_field";
                sf.obj = thisSlot ? thisSlot->slot : "$this";
                sf.field = t.name;
                sf.src = tmp;
                sf.line = t.line;
                emit(sf);
            }
        }
    } else if (const auto* es = dynamic_cast<const ExprStmt*>(stmt)) {
        compileExpr(es->expr.get());
    }
}

std::string CfgIrGenerator::compileExpr(const Expr* expr) {
    if (!expr) return "";

    if (const auto* il = dynamic_cast<const IntLiteralExpr*>(expr)) {
        std::string t = newTemp();
        CfgOp op; op.op = "const"; op.dest = t; op.vtype = "int"; op.intVal = il->value; op.line = il->line;
        emit(op);
        return t;
    }
    if (const auto* dl = dynamic_cast<const DoubleLiteralExpr*>(expr)) {
        std::string t = newTemp();
        CfgOp op; op.op = "const"; op.dest = t; op.vtype = "double"; op.doubleVal = dl->value; op.line = dl->line;
        emit(op);
        return t;
    }
    if (const auto* bl = dynamic_cast<const BoolLiteralExpr*>(expr)) {
        std::string t = newTemp();
        CfgOp op; op.op = "const"; op.dest = t; op.vtype = "bool"; op.boolVal = bl->value; op.line = bl->line;
        emit(op);
        return t;
    }
    if (const auto* sl = dynamic_cast<const StringLiteralExpr*>(expr)) {
        std::string t = newTemp();
        CfgOp op; op.op = "const"; op.dest = t; op.vtype = "string"; op.strVal = sl->value; op.line = sl->line;
        emit(op);
        return t;
    }
    if (dynamic_cast<const ThisExpr*>(expr)) {
        const SlotEntry* loc = lookupSlot("this");
        return loc ? loc->slot : "$this";
    }
    if (const auto* v = dynamic_cast<const VarExpr*>(expr)) {
        const SlotEntry* loc = lookupSlot(v->name);
        if (loc) return loc->slot;
        const SlotEntry* thisSlot = lookupSlot("this");
        std::string t = newTemp();
        CfgOp gf;
        gf.op = "get_field";
        gf.dest = t;
        gf.obj = thisSlot ? thisSlot->slot : "$this";
        gf.field = v->name;
        gf.line = v->line;
        emit(gf);
        return t;
    }
    if (const auto* u = dynamic_cast<const UnaryExpr*>(expr)) {
        std::string src = compileExpr(u->operand.get());
        std::string t = newTemp();
        CfgOp op;
        op.op = "unary";
        op.dest = t;
        op.uop = u->op;
        op.src = src;
        op.line = u->line;
        emit(op);
        return t;
    }
    if (const auto* upd = dynamic_cast<const UpdateExpr*>(expr)) {
        std::string dop = (upd->op == "++") ? "+" : "-";
        std::string one = newTemp();
        CfgOp cone; cone.op = "const"; cone.dest = one; cone.vtype = "int"; cone.intVal = 1; cone.line = upd->line;
        emit(cone);

        if (const auto* v = dynamic_cast<const VarExpr*>(upd->target.get())) {
            const SlotEntry* loc = lookupSlot(v->name);
            if (loc) {
                std::string oldV = newTemp();
                CfgOp mv; mv.op = "mov"; mv.dest = oldV; mv.src = loc->slot; mv.line = upd->line;
                emit(mv);
                CfgOp add; add.op = "binop"; add.dest = loc->slot; add.bop = dop;
                add.left = loc->slot; add.right = one;
                add.isDouble = (loc->type.kind == DataType::DOUBLE);
                add.line = upd->line;
                emit(add);
                return upd->isPrefix ? loc->slot : oldV;
            }
            const SlotEntry* thisSlot = lookupSlot("this");
            std::string thisReg = thisSlot ? thisSlot->slot : "$this";
            std::string oldV = newTemp();
            std::string newV = newTemp();
            CfgOp gf; gf.op = "get_field"; gf.dest = oldV; gf.obj = thisReg; gf.field = v->name; gf.line = upd->line;
            emit(gf);
            CfgOp add; add.op = "binop"; add.dest = newV; add.bop = dop; add.left = oldV; add.right = one; add.line = upd->line;
            emit(add);
            CfgOp sf; sf.op = "set_field"; sf.obj = thisReg; sf.field = v->name; sf.src = newV; sf.line = upd->line;
            emit(sf);
            return upd->isPrefix ? newV : oldV;
        }
        if (const auto* m = dynamic_cast<const MemberAccessExpr*>(upd->target.get())) {
            std::string obj = compileExpr(m->object.get());
            std::string oldV = newTemp();
            std::string newV = newTemp();
            CfgOp gf; gf.op = "get_field"; gf.dest = oldV; gf.obj = obj; gf.field = m->member; gf.line = upd->line;
            emit(gf);
            CfgOp add; add.op = "binop"; add.dest = newV; add.bop = dop; add.left = oldV; add.right = one; add.line = upd->line;
            emit(add);
            CfgOp sf; sf.op = "set_field"; sf.obj = obj; sf.field = m->member; sf.src = newV; sf.line = upd->line;
            emit(sf);
            return upd->isPrefix ? newV : oldV;
        }
        if (const auto* ix = dynamic_cast<const IndexExpr*>(upd->target.get())) {
            std::string arr = compileExpr(ix->array.get());
            std::string idx = compileExpr(ix->index.get());
            std::string oldV = newTemp();
            std::string newV = newTemp();
            CfgOp ag; ag.op = "arr_get"; ag.dest = oldV; ag.arr = arr; ag.idx = idx; ag.line = upd->line;
            emit(ag);
            CfgOp add; add.op = "binop"; add.dest = newV; add.bop = dop; add.left = oldV; add.right = one; add.line = upd->line;
            emit(add);
            CfgOp as; as.op = "arr_set"; as.arr = arr; as.idx = idx; as.src = newV; as.line = upd->line;
            emit(as);
            return upd->isPrefix ? newV : oldV;
        }
        return "";
    }
    if (const auto* tern = dynamic_cast<const TernaryExpr*>(expr)) {
        std::string res = newTemp();
        std::string cond = compileExpr(tern->condition.get());
        std::string tLbl = newBlock("tern.true");
        std::string fLbl = newBlock("tern.false");
        std::string eLbl = newBlock("tern.end");
        terminate(CfgTerminator{"cbr", "", cond, tLbl, fLbl, "", tern->line, false});

        switchTo(tLbl);
        std::string tv = compileExpr(tern->thenExpr.get());
        CfgOp mt; mt.op = "mov"; mt.dest = res; mt.src = tv; mt.line = tern->line;
        emit(mt);
        terminate(CfgTerminator{"br", eLbl, "", "", "", "", tern->line, false});

        switchTo(fLbl);
        std::string fv = compileExpr(tern->elseExpr.get());
        CfgOp mf; mf.op = "mov"; mf.dest = res; mf.src = fv; mf.line = tern->line;
        emit(mf);
        terminate(CfgTerminator{"br", eLbl, "", "", "", "", tern->line, false});

        switchTo(eLbl);
        return res;
    }
    if (const auto* bin = dynamic_cast<const BinaryExpr*>(expr)) {
        if (bin->op == "&&") {
            std::string res = newTemp();
            std::string lhs = compileExpr(bin->left.get());
            std::string rhsLbl = newBlock("and.rhs");
            std::string falseLbl = newBlock("and.false");
            std::string endLbl = newBlock("and.end");
            terminate(CfgTerminator{"cbr", "", lhs, rhsLbl, falseLbl, "", bin->line, false});

            switchTo(rhsLbl);
            std::string rhs = compileExpr(bin->right.get());
            CfgOp tb; tb.op = "to_bool"; tb.dest = res; tb.src = rhs; tb.line = bin->line;
            emit(tb);
            terminate(CfgTerminator{"br", endLbl, "", "", "", "", bin->line, false});

            switchTo(falseLbl);
            CfgOp cf; cf.op = "const"; cf.dest = res; cf.vtype = "bool"; cf.boolVal = false; cf.line = bin->line;
            emit(cf);
            terminate(CfgTerminator{"br", endLbl, "", "", "", "", bin->line, false});

            switchTo(endLbl);
            return res;
        }
        if (bin->op == "||") {
            std::string res = newTemp();
            std::string lhs = compileExpr(bin->left.get());
            std::string trueLbl = newBlock("or.true");
            std::string rhsLbl = newBlock("or.rhs");
            std::string endLbl = newBlock("or.end");
            terminate(CfgTerminator{"cbr", "", lhs, trueLbl, rhsLbl, "", bin->line, false});

            switchTo(trueLbl);
            CfgOp ct; ct.op = "const"; ct.dest = res; ct.vtype = "bool"; ct.boolVal = true; ct.line = bin->line;
            emit(ct);
            terminate(CfgTerminator{"br", endLbl, "", "", "", "", bin->line, false});

            switchTo(rhsLbl);
            std::string rhs = compileExpr(bin->right.get());
            CfgOp tb; tb.op = "to_bool"; tb.dest = res; tb.src = rhs; tb.line = bin->line;
            emit(tb);
            terminate(CfgTerminator{"br", endLbl, "", "", "", "", bin->line, false});

            switchTo(endLbl);
            return res;
        }

        std::string l = compileExpr(bin->left.get());
        std::string r = compileExpr(bin->right.get());
        std::string d = newTemp();
        bool isDbl = (bin->left->inferredType.kind == DataType::DOUBLE ||
                      bin->right->inferredType.kind == DataType::DOUBLE);
        CfgOp op;
        op.op = "binop";
        op.dest = d;
        op.bop = bin->op;
        op.left = l;
        op.right = r;
        op.isDouble = isDbl;
        op.line = bin->line;
        emit(op);
        return d;
    }
    if (const auto* ix = dynamic_cast<const IndexExpr*>(expr)) {
        std::string arr = compileExpr(ix->array.get());
        std::string idx = compileExpr(ix->index.get());
        std::string d = newTemp();
        CfgOp op; op.op = "arr_get"; op.dest = d; op.arr = arr; op.idx = idx; op.line = ix->line;
        emit(op);
        return d;
    }
    if (const auto* call = dynamic_cast<const CallExpr*>(expr)) {
        if (!curOwner_.empty()) {
            const auto& vt = classes_[curOwner_].vtable;
            auto vit = vt.find(call->callee);
            if (vit != vt.end()) {
                const std::vector<Param>* pDefs = fnParamDefs_[vit->second];
                std::vector<std::string> args = fillDefaultArgs(pDefs, call->args);
                std::string d = newTemp();
                const SlotEntry* thisSlot = lookupSlot("this");
                CfgOp op;
                op.op = "vcall";
                op.dest = d;
                op.obj = thisSlot ? thisSlot->slot : "$this";
                op.method = call->callee;
                op.args = args;
                op.line = call->line;
                emit(op);
                return d;
            }
        }
        const std::vector<Param>* pDefs = fnParamDefs_[call->callee];
        std::vector<std::string> args = fillDefaultArgs(pDefs, call->args);
        std::string d = newTemp();
        CfgOp op;
        op.op = "call";
        op.dest = d;
        op.callee = call->callee;
        op.args = args;
        op.line = call->line;
        emit(op);
        return d;
    }
    if (const auto* mem = dynamic_cast<const MemberAccessExpr*>(expr)) {
        std::string obj = compileExpr(mem->object.get());
        std::string d = newTemp();
        CfgOp op; op.op = "get_field"; op.dest = d; op.obj = obj; op.field = mem->member; op.line = mem->line;
        emit(op);
        return d;
    }
    if (const auto* mc = dynamic_cast<const MethodCallExpr*>(expr)) {
        std::string obj = compileExpr(mc->object.get());
        const TypeRef& ot = mc->object->inferredType;
        if ((ot.kind == DataType::ARRAY || ot.kind == DataType::STRING) &&
            (mc->method == "size" || mc->method == "length")) {
            std::string d = newTemp();
            CfgOp op; op.op = "len"; op.dest = d; op.src = obj; op.line = mc->line;
            emit(op);
            return d;
        }
        const std::vector<Param>* pDefs = nullptr;
        if (ot.kind == DataType::CLASS) {
            auto cit = classes_.find(ot.className);
            if (cit != classes_.end()) {
                auto vit = cit->second.vtable.find(mc->method);
                if (vit != cit->second.vtable.end()) {
                    pDefs = fnParamDefs_[vit->second];
                }
            }
        }
        std::vector<std::string> args = fillDefaultArgs(pDefs, mc->args);
        std::string d = newTemp();
        CfgOp op; op.op = "vcall"; op.dest = d; op.obj = obj; op.method = mc->method; op.args = args; op.line = mc->line;
        emit(op);
        return d;
    }
    return "";
}

static std::string joinVec(const std::vector<std::string>& v, const std::string& sep) {
    std::ostringstream oss;
    for (size_t i = 0; i < v.size(); ++i) {
        if (i > 0) oss << sep;
        oss << v[i];
    }
    return oss.str();
}

std::string formatCfgOp(const CfgOp& op) {
    std::ostringstream oss;
    if (op.op == "const") {
        oss << op.dest << " = const " << op.vtype << " ";
        if (op.vtype == "string") oss << "\"" << op.strVal << "\"";
        else if (op.vtype == "double") oss << op.doubleVal;
        else if (op.vtype == "bool") oss << (op.boolVal ? "true" : "false");
        else oss << op.intVal;
    } else if (op.op == "mov") {
        oss << op.dest << " = mov " << op.src;
    } else if (op.op == "unary") {
        oss << op.dest << " = " << op.uop << " " << op.src;
    } else if (op.op == "binop") {
        oss << op.dest << " = " << (op.isDouble ? "f" : "") << op.bop << " " << op.left << ", " << op.right;
    } else if (op.op == "to_bool") {
        oss << op.dest << " = bool " << op.src;
    } else if (op.op == "new_obj") {
        oss << op.dest << " = alloc " << op.cls;
    } else if (op.op == "new_arr") {
        oss << op.dest << " = alloc_arr[" << op.elemKind << "] ";
        if (!op.elemRegs.empty() || op.sizeReg.empty()) oss << "{" << joinVec(op.elemRegs, ", ") << "}";
        else oss << op.sizeReg;
    } else if (op.op == "arr_get") {
        oss << op.dest << " = " << op.arr << "[" << op.idx << "]";
    } else if (op.op == "arr_set") {
        oss << op.arr << "[" << op.idx << "] = " << op.src;
    } else if (op.op == "len") {
        oss << op.dest << " = len " << op.src;
    } else if (op.op == "get_field") {
        oss << op.dest << " = getfield " << op.obj << "." << op.field;
    } else if (op.op == "set_field") {
        oss << "setfield " << op.obj << "." << op.field << ", " << op.src;
    } else if (op.op == "call") {
        if (!op.dest.empty()) oss << op.dest << " = ";
        oss << "call @" << op.callee << "(" << joinVec(op.args, ", ") << ")";
    } else if (op.op == "vcall") {
        if (!op.dest.empty()) oss << op.dest << " = ";
        oss << "vcall " << op.obj << "." << op.method << "(" << joinVec(op.args, ", ") << ")";
    } else if (op.op == "out") {
        oss << "out" << (op.nl ? "_ln" : "") << " " << op.src;
    } else if (op.op == "out_nl") {
        oss << "out_nl";
    } else if (op.op == "in_read") {
        oss << op.dest << " = read_cin(" << op.vtype << ")";
    } else {
        oss << op.op;
    }
    return oss.str();
}

std::string formatCfgTerminator(const CfgTerminator& t) {
    if (!t.present) return "unreachable";
    if (t.kind == "br") return "br %" + t.target;
    if (t.kind == "cbr") return "cbr " + t.cond + ", %" + t.t + ", %" + t.f;
    if (t.kind == "ret") return t.src.empty() ? "ret void" : ("ret " + t.src);
    return t.kind;
}

std::string formatCfg(const CfgProgram& cfg) {
    std::ostringstream oss;
    oss << "=== Control-Flow Graph & Basic-Block IR ===\n";
    for (const auto& cname : cfg.classOrder) {
        const auto& c = cfg.classes.at(cname);
        oss << "type %" << c.name;
        if (!c.baseClass.empty()) oss << " extends %" << c.baseClass;
        oss << " { " << joinVec(c.fields, ", ") << " }\n";
    }
    if (!cfg.classOrder.empty()) oss << "\n";

    for (const auto& fname : cfg.functionOrder) {
        const auto& fn = cfg.functions.at(fname);
        oss << "define " << typeRefToString(fn.returnType) << " @" << fn.name
            << "(" << joinVec(fn.params, ", ") << ") {\n";
        for (const auto& lbl : fn.blockOrder) {
            const auto& bb = fn.blocks.at(lbl);
            oss << "  " << lbl << ":\n";
            for (const auto& op : bb.ops) {
                oss << "    " << formatCfgOp(op) << "\n";
            }
            oss << "    " << formatCfgTerminator(bb.terminator) << "\n";
        }
        oss << "}\n\n";
    }
    return oss.str();
}
