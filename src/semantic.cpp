#include "semantic.h"
#include <algorithm>
#include <iomanip>
#include <unordered_set>

SemanticError SemanticAnalyzer::error(int line, int col, const std::string& code,
                                      const std::string& msg, int length, const std::string& hint) const {
    return SemanticError(msg, line, col, code, std::max(1, length), hint);
}

void SemanticAnalyzer::warn(const std::string& code, const std::string& msg,
                            int line, int col, const std::string& hint) {
    warnings_.push_back(Diagnostic{"warning", "Semantic", code, msg, line, col, 1, hint});
}

void SemanticAnalyzer::pushScope(const std::string& label) {
    scopes_.emplace_back();
    scopeLabels_.push_back(label);
}

void SemanticAnalyzer::popScope(bool checkUnused) {
    if (scopes_.empty()) return;
    if (checkUnused) {
        for (const auto& kv : scopes_.back()) {
            const VarSymbol& entry = kv.second;
            if (entry.kind == "local" && !entry.used &&
                (entry.name.empty() || entry.name[0] != '_')) {
                warn("W0101", "Unused local variable '" + entry.name + "'",
                     entry.line, entry.column,
                     "Remove '" + entry.name + "' or prefix with '_'");
            }
        }
    }
    scopes_.pop_back();
    scopeLabels_.pop_back();
}

void SemanticAnalyzer::declareVar(const std::string& name, const TypeRef& type,
                                  const std::string& kind, int line, int col,
                                  const std::string& visibility) {
    auto& current = scopes_.back();
    if (current.find(name) != current.end()) {
        throw error(line, col, "E0301",
                    "Identifier '" + name + "' is already declared in this scope",
                    static_cast<int>(name.size()));
    }
    // Check shadowing in enclosing local scopes (not global index 0)
    if (kind == "local" && scopes_.size() >= 3) {
        for (size_t i = scopes_.size() - 2; i >= 1; --i) {
            if (scopes_[i].find(name) != scopes_[i].end()) {
                warn("W0103", "Variable '" + name + "' shadows declaration in outer scope", line, col);
                break;
            }
        }
    }
    std::string label = scopeLabels_.empty() ? "global" : scopeLabels_.back();
    VarSymbol sym{name, type, kind, line, col, label, visibility, false};
    current[name] = sym;
    recordedSymbols_.push_back(sym);
}

VarSymbol* SemanticAnalyzer::lookupVar(const std::string& name, bool markUsed) {
    for (int i = static_cast<int>(scopes_.size()) - 1; i >= 0; --i) {
        auto it = scopes_[i].find(name);
        if (it != scopes_[i].end()) {
            if (markUsed) it->second.used = true;
            return &it->second;
        }
    }
    return nullptr;
}

void SemanticAnalyzer::validateTypeExists(const TypeRef& type, int line, int col) const {
    if (type.kind == DataType::CLASS && classes_.find(type.className) == classes_.end()) {
        throw error(line, col, "E0302", "Unknown type '" + type.className + "'",
                    static_cast<int>(type.className.size()));
    }
    if (type.kind == DataType::ARRAY && type.elemType) {
        validateTypeExists(*type.elemType, line, col);
    }
}

bool SemanticAnalyzer::isSameOrDerived(const std::string& derived, const std::string& base) const {
    std::string cur = derived;
    while (!cur.empty()) {
        if (cur == base) return true;
        auto it = classes_.find(cur);
        if (it == classes_.end()) break;
        cur = it->second.baseClass;
    }
    return false;
}

const FieldInfo* SemanticAnalyzer::resolveField(const std::string& className, const std::string& fieldName) const {
    std::string cur = className;
    while (!cur.empty()) {
        auto it = classes_.find(cur);
        if (it == classes_.end()) break;
        auto fit = it->second.fieldMap.find(fieldName);
        if (fit != it->second.fieldMap.end()) return &fit->second;
        cur = it->second.baseClass;
    }
    return nullptr;
}

const FunctionSignature* SemanticAnalyzer::resolveMethod(const std::string& className, const std::string& methodName) const {
    std::string cur = className;
    while (!cur.empty()) {
        auto it = classes_.find(cur);
        if (it == classes_.end()) break;
        auto mit = it->second.methods.find(methodName);
        if (mit != it->second.methods.end()) return &mit->second;
        cur = it->second.baseClass;
    }
    return nullptr;
}

bool SemanticAnalyzer::canAccess(bool isPublic, const std::string& ownerClass) const {
    return isPublic || currentClass_ == ownerClass;
}

void SemanticAnalyzer::checkMemberAccess(bool isPublic, const std::string& ownerClass,
                                         const std::string& memberName, int line, int col,
                                         const std::string& code) const {
    if (!canAccess(isPublic, ownerClass)) {
        throw error(line, col, code,
                    "Cannot access private member '" + memberName + "' of class '" + ownerClass + "'");
    }
}

void SemanticAnalyzer::assertAssignable(const TypeRef& expected, const TypeRef& actual,
                                        int line, int col, const std::string& ctx) const {
    if (expected == actual) return;
    if (isNumericType(expected) && isNumericType(actual)) return;
    if (expected.kind == DataType::CLASS && actual.kind == DataType::CLASS &&
        isSameOrDerived(actual.className, expected.className)) {
        return;
    }
    throw error(line, col, "E0311",
                "Type mismatch in " + ctx + ": expected '" + typeRefToString(expected) +
                "', got '" + typeRefToString(actual) + "'");
}

void SemanticAnalyzer::checkCallArgs(const FunctionSignature& sig, const std::vector<ExprPtr>& args,
                                     const std::string& label, int line, int col) {
    size_t requiredCount = 0;
    for (bool hasDef : sig.paramHasDefault) {
        if (!hasDef) requiredCount++;
    }
    if (args.size() < requiredCount || args.size() > sig.paramTypes.size()) {
        std::string expectedStr = (requiredCount == sig.paramTypes.size())
            ? std::to_string(sig.paramTypes.size())
            : (std::to_string(requiredCount) + ".." + std::to_string(sig.paramTypes.size()));
        throw error(line, col, "E0312",
                    label + " expects " + expectedStr + " argument(s), but got " +
                    std::to_string(args.size()));
    }
    for (size_t i = 0; i < args.size(); ++i) {
        TypeRef at = analyzeExpr(args[i].get());
        assertAssignable(sig.paramTypes[i], at, args[i]->line, args[i]->column,
                         "argument " + std::to_string(i + 1) + " of " + label);
    }
}

void SemanticAnalyzer::buildClassHierarchy(const Program& program) {
    for (const auto& cls : program.classes) {
        if (classes_.find(cls->name) != classes_.end()) {
            throw error(cls->line, cls->column, "E0303", "Duplicate class '" + cls->name + "'");
        }
        ClassInfo info;
        info.name = cls->name;
        info.baseClass = cls->baseClass;
        info.line = cls->line;
        classes_[cls->name] = info;
        recordedSymbols_.push_back(VarSymbol{
            cls->name, TypeRef::makeClass(cls->name), "class", cls->line, cls->column,
            "global", cls->baseClass.empty() ? "public" : ("extends " + cls->baseClass), true
        });
    }

    for (const auto& cls : program.classes) {
        if (!cls->baseClass.empty()) {
            if (classes_.find(cls->baseClass) == classes_.end()) {
                throw error(cls->line, cls->column, "E0304",
                            "Base class '" + cls->baseClass + "' not found");
            }
            std::unordered_set<std::string> visited;
            visited.insert(cls->name);
            std::string cur = cls->baseClass;
            while (!cur.empty()) {
                if (visited.count(cur)) {
                    throw error(cls->line, cls->column, "E0305",
                                "Cyclic inheritance involving class '" + cls->name + "'");
                }
                visited.insert(cur);
                cur = classes_[cur].baseClass;
            }
        }
    }

    // Compute field offsets and register methods
    std::unordered_set<std::string> built;
    auto buildFields = [&](auto& rec, const std::string& name) -> void {
        if (built.count(name)) return;
        const ClassDecl* decl = nullptr;
        for (const auto& c : program.classes) {
            if (c->name == name) { decl = c.get(); break; }
        }
        if (!decl) return;
        if (!decl->baseClass.empty()) {
            rec(rec, decl->baseClass);
        }

        ClassInfo& info = this->classes_[name];
        int offset = decl->baseClass.empty() ? 0 : static_cast<int>(this->classes_[decl->baseClass].fields.size());
        if (!decl->baseClass.empty()) {
            info.fields = this->classes_[decl->baseClass].fields;
        }

        for (const auto& f : decl->fields) {
            this->validateTypeExists(f.type, f.line, f.column);
            if (info.fieldMap.find(f.name) != info.fieldMap.end()) {
                throw this->error(f.line, f.column, "E0306",
                            "Duplicate field '" + f.name + "' in class '" + name + "'");
            }
            FieldInfo fi{f.name, f.type, f.isPublic, name, offset++, f.line};
            info.fields.push_back(fi);
            info.fieldMap[f.name] = fi;
            this->recordedSymbols_.push_back(VarSymbol{
                f.name, f.type, "field", f.line, f.column,
                "class " + name, f.isPublic ? "public" : "private", true
            });
        }

        for (const auto& m : decl->methods) {
            this->validateTypeExists(m->returnType, m->line, m->column);
            FunctionSignature sig;
            sig.name = m->name;
            sig.returnType = m->returnType;
            sig.isPublic = m->isPublic;
            sig.isConstructor = m->isConstructor;
            sig.ownerClass = name;
            sig.line = m->line;
            for (const auto& p : m->params) {
                this->validateTypeExists(p.type, p.line, p.column);
                sig.paramTypes.push_back(p.type);
                sig.paramHasDefault.push_back(p.defaultVal != nullptr);
                if (p.defaultVal) {
                    TypeRef dt = this->analyzeExpr(p.defaultVal.get());
                    this->assertAssignable(p.type, dt, p.line, p.column,
                                     "default value for parameter '" + p.name + "'");
                }
            }
            if (m->isConstructor) {
                if (info.hasConstructor) {
                    throw this->error(m->line, m->column, "E0307",
                                "Multiple constructors in class '" + name + "' are not supported");
                }
                info.constructor = sig;
                info.hasConstructor = true;
            } else {
                if (info.methods.find(m->name) != info.methods.end()) {
                    throw this->error(m->line, m->column, "E0308",
                                "Duplicate method '" + m->name + "' in class '" + name + "'");
                }
                info.methods[m->name] = sig;
            }
            this->recordedSymbols_.push_back(VarSymbol{
                m->name, m->returnType, m->isConstructor ? "constructor" : "method",
                m->line, m->column, "class " + name, m->isPublic ? "public" : "private", true
            });
        }

        built.insert(name);
    };

    for (const auto& c : program.classes) {
        buildFields(buildFields, c->name);
    }
}

void SemanticAnalyzer::analyze(const Program& program) {
    classes_.clear();
    functions_.clear();
    scopes_.clear();
    scopeLabels_.clear();
    recordedSymbols_.clear();
    warnings_.clear();
    currentFunction_ = nullptr;
    currentClass_.clear();
    loopDepth_ = 0;
    switchDepth_ = 0;

    pushScope("global");

    buildClassHierarchy(program);

    for (const auto& fn : program.functions) {
        validateTypeExists(fn->returnType, fn->line, fn->column);
        if (functions_.find(fn->name) != functions_.end()) {
            throw error(fn->line, fn->column, "E0309", "Duplicate function '" + fn->name + "'");
        }
        FunctionSignature sig;
        sig.name = fn->name;
        sig.returnType = fn->returnType;
        sig.isPublic = true;
        sig.line = fn->line;
        for (const auto& p : fn->params) {
            validateTypeExists(p.type, p.line, p.column);
            sig.paramTypes.push_back(p.type);
            sig.paramHasDefault.push_back(p.defaultVal != nullptr);
            if (p.defaultVal) {
                TypeRef dt = analyzeExpr(p.defaultVal.get());
                assertAssignable(p.type, dt, p.line, p.column,
                                 "default value for parameter '" + p.name + "'");
            }
        }
        functions_[fn->name] = sig;
        recordedSymbols_.push_back(VarSymbol{
            fn->name, fn->returnType, "function", fn->line, fn->column, "global", "public", true
        });
    }

    if (functions_.find("main") == functions_.end()) {
        throw error(1, 1, "E0310", "Program must define a 'main()' function",
                    1, "Add int main() { return 0; }");
    }

    for (const auto& cls : program.classes) {
        currentClass_ = cls->name;
        for (const auto& m : cls->methods) {
            analyzeFunction(*m, cls->name + "::" + m->name);
        }
        currentClass_.clear();
    }

    for (const auto& fn : program.functions) {
        analyzeFunction(*fn, fn->name);
    }

    popScope(false);
}

void SemanticAnalyzer::analyzeFunction(const FunctionDecl& fn, const std::string& scopeLabel) {
    currentFunction_ = &fn;
    pushScope(scopeLabel);
    for (const auto& p : fn.params) {
        validateTypeExists(p.type, p.line, p.column);
        declareVar(p.name, p.type, "param", p.line, p.column, "param");
    }
    if (fn.body) {
        analyzeBlockStatements(fn.body->statements);
    }
    popScope(true);
    currentFunction_ = nullptr;
}

void SemanticAnalyzer::analyzeBlockStatements(const std::vector<StmtPtr>& statements) {
    bool terminated = false;
    for (const auto& s : statements) {
        if (terminated) {
            warn("W0102", "Unreachable code after control-flow terminator",
                 s->line, s->column, "Remove unreachable statement");
            terminated = false;
        }
        analyzeStmt(s.get());
        if (dynamic_cast<const ReturnStmt*>(s.get()) ||
            dynamic_cast<const BreakStmt*>(s.get()) ||
            dynamic_cast<const ContinueStmt*>(s.get())) {
            terminated = true;
        }
    }
}

void SemanticAnalyzer::analyzeStmt(const Stmt* stmt) {
    if (!stmt) return;

    if (const auto* block = dynamic_cast<const BlockStmt*>(stmt)) {
        pushScope("block@" + std::to_string(block->line));
        analyzeBlockStatements(block->statements);
        popScope(true);
    } else if (const auto* decl = dynamic_cast<const VarDeclStmt*>(stmt)) {
        validateTypeExists(decl->type, decl->line, decl->column);
        if (decl->type.kind == DataType::VOID) {
            throw error(decl->line, decl->column, "E0313",
                        "Variable '" + decl->name + "' cannot have type void");
        }
        if (decl->initializer) {
            TypeRef it = analyzeExpr(decl->initializer.get());
            assertAssignable(decl->type, it, decl->line, decl->column,
                             "initialization of '" + decl->name + "'");
        }
        if (decl->hasCtorCall) {
            if (decl->type.kind != DataType::CLASS) {
                throw error(decl->line, decl->column, "E0314",
                            "Constructor syntax requires a class type");
            }
            const ClassInfo& info = classes_.at(decl->type.className);
            if (!info.hasConstructor) {
                if (!decl->ctorArgs.empty()) {
                    throw error(decl->line, decl->column, "E0315",
                                "Class '" + info.name + "' has no constructor taking " +
                                std::to_string(decl->ctorArgs.size()) + " argument(s)");
                }
            } else {
                checkMemberAccess(info.constructor.isPublic, info.name, info.name,
                                  decl->line, decl->column, "E0316");
                checkCallArgs(info.constructor, decl->ctorArgs,
                              "constructor '" + info.name + "'", decl->line, decl->column);
            }
        }
        declareVar(decl->name, decl->type, "local", decl->line, decl->column);
    } else if (const auto* adecl = dynamic_cast<const ArrayDeclStmt*>(stmt)) {
        validateTypeExists(adecl->elemType, adecl->line, adecl->column);
        if (adecl->elemType.kind == DataType::VOID) {
            throw error(adecl->line, adecl->column, "E0317", "Array element type cannot be void");
        }
        if (!adecl->sizeExpr && !adecl->hasInitList) {
            throw error(adecl->line, adecl->column, "E0318",
                        "Array '" + adecl->name + "' must specify size or initializer list");
        }
        if (adecl->sizeExpr) {
            TypeRef st = analyzeExpr(adecl->sizeExpr.get());
            if (st.kind != DataType::INT) {
                throw error(adecl->line, adecl->column, "E0319", "Array size must be an integer");
            }
        }
        if (adecl->hasInitList) {
            for (const auto& el : adecl->elements) {
                TypeRef et = analyzeExpr(el.get());
                assertAssignable(adecl->elemType, et, el->line, el->column,
                                 "array '" + adecl->name + "' element");
            }
        }
        declareVar(adecl->name, adecl->type, "local", adecl->line, adecl->column);
    } else if (const auto* assign = dynamic_cast<const AssignStmt*>(stmt)) {
        TypeRef vt = analyzeExpr(assign->value.get());
        VarSymbol* local = lookupVar(assign->name, false);
        if (local) {
            assertAssignable(local->type, vt, assign->line, assign->column,
                             "assignment to '" + assign->name + "'");
            return;
        }
        if (!currentClass_.empty()) {
            const FieldInfo* f = resolveField(currentClass_, assign->name);
            if (f) {
                checkMemberAccess(f->isPublic, f->ownerClass, assign->name,
                                  assign->line, assign->column, "E0320");
                assertAssignable(f->type, vt, assign->line, assign->column,
                                 "assignment to '" + assign->name + "'");
                return;
            }
        }
        throw error(assign->line, assign->column, "E0321",
                    "Undeclared variable '" + assign->name + "'",
                    static_cast<int>(assign->name.size()));
    } else if (const auto* mAssign = dynamic_cast<const MemberAssignStmt*>(stmt)) {
        TypeRef ot = analyzeExpr(mAssign->object.get());
        if (ot.kind != DataType::CLASS) {
            throw error(mAssign->line, mAssign->column, "E0322",
                        "Member access on non-class '" + typeRefToString(ot) + "'");
        }
        const FieldInfo* f = resolveField(ot.className, mAssign->member);
        if (!f) {
            throw error(mAssign->line, mAssign->column, "E0323",
                        "Class '" + ot.className + "' has no field '" + mAssign->member + "'");
        }
        checkMemberAccess(f->isPublic, f->ownerClass, mAssign->member,
                          mAssign->line, mAssign->column, "E0324");
        TypeRef vt = analyzeExpr(mAssign->value.get());
        assertAssignable(f->type, vt, mAssign->line, mAssign->column,
                         "assignment to '" + mAssign->member + "'");
    } else if (const auto* iAssign = dynamic_cast<const IndexAssignStmt*>(stmt)) {
        TypeRef arrT = analyzeExpr(iAssign->array.get());
        if (arrT.kind != DataType::ARRAY) {
            throw error(iAssign->line, iAssign->column, "E0325",
                        "Cannot index non-array type '" + typeRefToString(arrT) + "'");
        }
        TypeRef idxT = analyzeExpr(iAssign->index.get());
        if (idxT.kind != DataType::INT) {
            throw error(iAssign->line, iAssign->column, "E0326", "Array index must be int");
        }
        TypeRef valT = analyzeExpr(iAssign->value.get());
        if (arrT.elemType) {
            assertAssignable(*arrT.elemType, valT, iAssign->line, iAssign->column, "array element assignment");
        }
    } else if (const auto* ifStmt = dynamic_cast<const IfStmt*>(stmt)) {
        TypeRef ct = analyzeExpr(ifStmt->condition.get());
        if (!isNumericType(ct)) {
            throw error(ifStmt->line, ifStmt->column, "E0327", "Condition in 'if' must be bool or numeric");
        }
        analyzeStmt(ifStmt->thenBranch.get());
        if (ifStmt->elseBranch) analyzeStmt(ifStmt->elseBranch.get());
    } else if (const auto* whileStmt = dynamic_cast<const WhileStmt*>(stmt)) {
        TypeRef ct = analyzeExpr(whileStmt->condition.get());
        if (!isNumericType(ct)) {
            throw error(whileStmt->line, whileStmt->column, "E0328", "Condition in 'while' must be bool or numeric");
        }
        loopDepth_++;
        analyzeStmt(whileStmt->body.get());
        loopDepth_--;
    } else if (const auto* doStmt = dynamic_cast<const DoWhileStmt*>(stmt)) {
        loopDepth_++;
        analyzeStmt(doStmt->body.get());
        loopDepth_--;
        TypeRef ct = analyzeExpr(doStmt->condition.get());
        if (!isNumericType(ct)) {
            throw error(doStmt->line, doStmt->column, "E0329", "Condition in 'do-while' must be bool or numeric");
        }
    } else if (const auto* forStmt = dynamic_cast<const ForStmt*>(stmt)) {
        pushScope("for@" + std::to_string(forStmt->line));
        if (forStmt->init) analyzeStmt(forStmt->init.get());
        if (forStmt->condition) {
            TypeRef ct = analyzeExpr(forStmt->condition.get());
            if (!isNumericType(ct)) {
                throw error(forStmt->line, forStmt->column, "E0330", "Condition in 'for' must be bool or numeric");
            }
        }
        if (forStmt->increment) analyzeStmt(forStmt->increment.get());
        loopDepth_++;
        analyzeStmt(forStmt->body.get());
        loopDepth_--;
        popScope(true);
    } else if (const auto* swStmt = dynamic_cast<const SwitchStmt*>(stmt)) {
        TypeRef dt = analyzeExpr(swStmt->discriminant.get());
        if (!isNumericType(dt) && dt.kind != DataType::STRING) {
            throw error(swStmt->line, swStmt->column, "E0331",
                        "Switch expression must be int, bool, or string");
        }
        switchDepth_++;
        for (const auto& c : swStmt->cases) {
            TypeRef tt = analyzeExpr(c.test.get());
            assertAssignable(dt, tt, c.line, c.column, "switch case");
            pushScope("case@" + std::to_string(c.line));
            analyzeBlockStatements(c.stmts);
            popScope(true);
        }
        if (swStmt->hasDefault) {
            pushScope("default@" + std::to_string(swStmt->defaultLine));
            analyzeBlockStatements(swStmt->defaultStmts);
            popScope(true);
        }
        switchDepth_--;
    } else if (const auto* brk = dynamic_cast<const BreakStmt*>(stmt)) {
        if (loopDepth_ <= 0 && switchDepth_ <= 0) {
            throw error(brk->line, brk->column, "E0332", "'break' statement not within a loop or switch");
        }
    } else if (const auto* cont = dynamic_cast<const ContinueStmt*>(stmt)) {
        if (loopDepth_ <= 0) {
            throw error(cont->line, cont->column, "E0333", "'continue' statement not within a loop");
        }
    } else if (const auto* ret = dynamic_cast<const ReturnStmt*>(stmt)) {
        TypeRef expected = currentFunction_->returnType;
        if (expected.kind == DataType::VOID) {
            if (ret->value) {
                throw error(ret->line, ret->column, "E0334",
                            "Void function '" + currentFunction_->name + "' cannot return a value");
            }
        } else {
            if (!ret->value) {
                throw error(ret->line, ret->column, "E0335",
                            "Function '" + currentFunction_->name + "' must return '" +
                            typeRefToString(expected) + "'");
            }
            TypeRef actual = analyzeExpr(ret->value.get());
            assertAssignable(expected, actual, ret->line, ret->column,
                             "return in '" + currentFunction_->name + "'");
        }
    } else if (const auto* pr = dynamic_cast<const PrintStmt*>(stmt)) {
        analyzeExpr(pr->value.get());
    } else if (const auto* coutStmt = dynamic_cast<const CoutStmt*>(stmt)) {
        for (const auto& item : coutStmt->items) {
            if (item) analyzeExpr(item.get());
        }
    } else if (const auto* cinStmt = dynamic_cast<const CinStmt*>(stmt)) {
        for (const auto& t : cinStmt->targets) {
            if (lookupVar(t.name, true)) continue;
            if (!currentClass_.empty()) {
                const FieldInfo* f = resolveField(currentClass_, t.name);
                if (f && canAccess(f->isPublic, f->ownerClass)) continue;
            }
            throw error(t.line, t.column, "E0336", "Undeclared variable '" + t.name + "' in cin",
                        static_cast<int>(t.name.size()));
        }
    } else if (const auto* es = dynamic_cast<const ExprStmt*>(stmt)) {
        analyzeExpr(es->expr.get());
    }
}

TypeRef SemanticAnalyzer::analyzeExpr(const Expr* expr) {
    TypeRef t = inferExpr(expr);
    if (expr) expr->inferredType = t;
    return t;
}

TypeRef SemanticAnalyzer::inferExpr(const Expr* expr) {
    if (!expr) return TypeRef::makeVoid();
    if (dynamic_cast<const IntLiteralExpr*>(expr)) return TypeRef::makeInt();
    if (dynamic_cast<const DoubleLiteralExpr*>(expr)) return TypeRef::makeDouble();
    if (dynamic_cast<const BoolLiteralExpr*>(expr)) return TypeRef::makeBool();
    if (dynamic_cast<const StringLiteralExpr*>(expr)) return TypeRef::makeString();

    if (const auto* t = dynamic_cast<const ThisExpr*>(expr)) {
        if (currentClass_.empty()) {
            throw error(t->line, t->column, "E0337", "'this' used outside class method");
        }
        return TypeRef::makeClass(currentClass_);
    }

    if (const auto* var = dynamic_cast<const VarExpr*>(expr)) {
        VarSymbol* sym = lookupVar(var->name, true);
        if (sym) return sym->type;
        if (!currentClass_.empty()) {
            const FieldInfo* f = resolveField(currentClass_, var->name);
            if (f) {
                checkMemberAccess(f->isPublic, f->ownerClass, var->name, var->line, var->column, "E0338");
                return f->type;
            }
        }
        throw error(var->line, var->column, "E0339",
                    "Undeclared identifier '" + var->name + "'",
                    static_cast<int>(var->name.size()));
    }

    if (const auto* unary = dynamic_cast<const UnaryExpr*>(expr)) {
        TypeRef t = analyzeExpr(unary->operand.get());
        if (unary->op == "-") {
            if (!isNumericType(t)) {
                throw error(unary->line, unary->column, "E0340", "Unary '-' requires numeric operand");
            }
            return (t.kind == DataType::DOUBLE) ? TypeRef::makeDouble() : TypeRef::makeInt();
        }
        if (unary->op == "!") {
            if (!isNumericType(t)) {
                throw error(unary->line, unary->column, "E0341", "Unary '!' requires bool or numeric operand");
            }
            return TypeRef::makeBool();
        }
        return t;
    }

    if (const auto* upd = dynamic_cast<const UpdateExpr*>(expr)) {
        if (!dynamic_cast<const VarExpr*>(upd->target.get()) &&
            !dynamic_cast<const MemberAccessExpr*>(upd->target.get()) &&
            !dynamic_cast<const IndexExpr*>(upd->target.get())) {
            throw error(upd->line, upd->column, "E0342",
                        "Operator '" + upd->op + "' requires assignable lvalue");
        }
        TypeRef t = analyzeExpr(upd->target.get());
        if (t.kind != DataType::INT && t.kind != DataType::DOUBLE) {
            throw error(upd->line, upd->column, "E0343",
                        "Operator '" + upd->op + "' requires numeric variable");
        }
        return t;
    }

    if (const auto* tern = dynamic_cast<const TernaryExpr*>(expr)) {
        TypeRef ct = analyzeExpr(tern->condition.get());
        if (!isNumericType(ct)) {
            throw error(tern->line, tern->column, "E0344", "Ternary condition must be bool or numeric");
        }
        TypeRef tt = analyzeExpr(tern->thenExpr.get());
        TypeRef et = analyzeExpr(tern->elseExpr.get());
        if (tt == et) return tt;
        if (isNumericType(tt) && isNumericType(et)) {
            return (tt.kind == DataType::DOUBLE || et.kind == DataType::DOUBLE)
                ? TypeRef::makeDouble()
                : TypeRef::makeInt();
        }
        throw error(tern->line, tern->column, "E0345",
                    "Incompatible ternary branch types '" + typeRefToString(tt) +
                    "' and '" + typeRefToString(et) + "'");
    }

    if (const auto* bin = dynamic_cast<const BinaryExpr*>(expr)) {
        TypeRef lt = analyzeExpr(bin->left.get());
        TypeRef rt = analyzeExpr(bin->right.get());
        const std::string& op = bin->op;

        if (op == "+" && lt.kind == DataType::STRING && rt.kind == DataType::STRING) {
            return TypeRef::makeString();
        }
        if (op == "+" || op == "-" || op == "*" || op == "/" || op == "%") {
            if (!isNumericType(lt) || !isNumericType(rt)) {
                throw error(bin->line, bin->column, "E0346",
                            "Operator '" + op + "' invalid for '" + typeRefToString(lt) +
                            "' and '" + typeRefToString(rt) + "'");
            }
            if (op == "/" || op == "%") {
                if (const auto* ri = dynamic_cast<const IntLiteralExpr*>(bin->right.get())) {
                    if (ri->value == 0) {
                        warn("W0104", std::string("Static ") + (op == "/" ? "division" : "modulo") + " by zero detected",
                             bin->line, bin->column);
                    }
                } else if (const auto* rd = dynamic_cast<const DoubleLiteralExpr*>(bin->right.get())) {
                    if (rd->value == 0.0) {
                        warn("W0104", "Static division by zero detected", bin->line, bin->column);
                    }
                }
            }
            if (op == "%" && (lt.kind == DataType::DOUBLE || rt.kind == DataType::DOUBLE)) {
                throw error(bin->line, bin->column, "E0347", "Modulo '%' requires integer operands");
            }
            return (lt.kind == DataType::DOUBLE || rt.kind == DataType::DOUBLE)
                ? TypeRef::makeDouble()
                : TypeRef::makeInt();
        }
        if (op == "<" || op == "<=" || op == ">" || op == ">=") {
            if (!isNumericType(lt) || !isNumericType(rt)) {
                throw error(bin->line, bin->column, "E0348",
                            "Comparison '" + op + "' requires numeric operands");
            }
            return TypeRef::makeBool();
        }
        if (op == "==" || op == "!=") {
            if (lt != rt && !(isNumericType(lt) && isNumericType(rt))) {
                throw error(bin->line, bin->column, "E0349",
                            "Cannot compare '" + typeRefToString(lt) + "' and '" + typeRefToString(rt) + "'");
            }
            return TypeRef::makeBool();
        }
        if (op == "&&" || op == "||") {
            if (!isNumericType(lt) || !isNumericType(rt)) {
                throw error(bin->line, bin->column, "E0350",
                            "Logical '" + op + "' requires bool or numeric operands");
            }
            return TypeRef::makeBool();
        }
        return TypeRef::makeInt();
    }

    if (const auto* idx = dynamic_cast<const IndexExpr*>(expr)) {
        TypeRef arrT = analyzeExpr(idx->array.get());
        TypeRef idxT = analyzeExpr(idx->index.get());
        if (idxT.kind != DataType::INT) {
            throw error(idx->line, idx->column, "E0351", "Index must be int");
        }
        if (arrT.kind != DataType::ARRAY || !arrT.elemType) {
            throw error(idx->line, idx->column, "E0352",
                        "Cannot index non-array type '" + typeRefToString(arrT) + "'");
        }
        return *arrT.elemType;
    }

    if (const auto* call = dynamic_cast<const CallExpr*>(expr)) {
        if (!currentClass_.empty()) {
            const FunctionSignature* msig = resolveMethod(currentClass_, call->callee);
            if (msig) {
                checkMemberAccess(msig->isPublic, msig->ownerClass, call->callee,
                                  call->line, call->column, "E0353");
                checkCallArgs(*msig, call->args, "method '" + call->callee + "'",
                              call->line, call->column);
                return msig->returnType;
            }
        }
        auto it = functions_.find(call->callee);
        if (it == functions_.end()) {
            throw error(call->line, call->column, "E0354",
                        "Call to undeclared function '" + call->callee + "'",
                        static_cast<int>(call->callee.size()));
        }
        checkCallArgs(it->second, call->args, "Function '" + call->callee + "'",
                      call->line, call->column);
        return it->second.returnType;
    }

    if (const auto* mem = dynamic_cast<const MemberAccessExpr*>(expr)) {
        TypeRef ot = analyzeExpr(mem->object.get());
        if (ot.kind != DataType::CLASS) {
            throw error(mem->line, mem->column, "E0355",
                        "Member access on non-class type '" + typeRefToString(ot) + "'");
        }
        const FieldInfo* f = resolveField(ot.className, mem->member);
        if (!f) {
            throw error(mem->line, mem->column, "E0356",
                        "Class '" + ot.className + "' has no field '" + mem->member + "'");
        }
        checkMemberAccess(f->isPublic, f->ownerClass, mem->member,
                          mem->line, mem->column, "E0357");
        return f->type;
    }

    if (const auto* mcall = dynamic_cast<const MethodCallExpr*>(expr)) {
        TypeRef ot = analyzeExpr(mcall->object.get());
        if ((ot.kind == DataType::ARRAY || ot.kind == DataType::STRING) &&
            (mcall->method == "size" || mcall->method == "length")) {
            if (!mcall->args.empty()) {
                throw error(mcall->line, mcall->column, "E0358",
                            mcall->method + "() takes 0 arguments");
            }
            return TypeRef::makeInt();
        }
        if (ot.kind != DataType::CLASS) {
            throw error(mcall->line, mcall->column, "E0359",
                        "Method call on non-class type '" + typeRefToString(ot) + "'");
        }
        const FunctionSignature* msig = resolveMethod(ot.className, mcall->method);
        if (!msig) {
            throw error(mcall->line, mcall->column, "E0360",
                        "Class '" + ot.className + "' has no method '" + mcall->method + "'");
        }
        checkMemberAccess(msig->isPublic, msig->ownerClass, mcall->method,
                          mcall->line, mcall->column, "E0361");
        checkCallArgs(*msig, mcall->args, "method '" + mcall->method + "'",
                      mcall->line, mcall->column);
        return msig->returnType;
    }

    return TypeRef::makeVoid();
}

void SemanticAnalyzer::dumpSymbolTable(std::ostream& out) const {
    out << "=== Symbol Table ===\n";
    out << std::left
        << std::setw(20) << "Scope"
        << std::setw(18) << "Name"
        << std::setw(13) << "Kind"
        << std::setw(14) << "Type"
        << std::setw(12) << "Vis"
        << "Line\n";
    out << std::string(82, '-') << "\n";
    for (const auto& sym : recordedSymbols_) {
        out << std::left
            << std::setw(20) << sym.scopeName
            << std::setw(18) << sym.name
            << std::setw(13) << sym.kind
            << std::setw(14) << typeRefToString(sym.type)
            << std::setw(12) << sym.visibility
            << sym.line << "\n";
    }
}
