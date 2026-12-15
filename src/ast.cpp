#include "ast.h"

void AstPrinter::printIndent(std::ostream& out, int indent) {
    for (int i = 0; i < indent; ++i) {
        out << "  ";
    }
}

void AstPrinter::print(const Program& program, std::ostream& out) {
    out << "Program\n";
    for (const auto& cls : program.classes) {
        printClass(*cls, out, 1);
    }
    for (const auto& fn : program.functions) {
        printFunction(*fn, out, 1);
    }
}

void AstPrinter::printClass(const ClassDecl& cls, std::ostream& out, int indent) {
    printIndent(out, indent);
    out << "ClassDecl: " << cls.name;
    if (!cls.baseClass.empty()) {
        out << " : public " << cls.baseClass;
    }
    out << "\n";
    for (const auto& f : cls.fields) {
        printIndent(out, indent + 1);
        out << (f.isPublic ? "public " : "private ")
            << "Field: " << typeRefToString(f.type) << " " << f.name << "\n";
    }
    for (const auto& m : cls.methods) {
        printFunction(*m, out, indent + 1);
    }
}

void AstPrinter::printFunction(const FunctionDecl& fn, std::ostream& out, int indent) {
    printIndent(out, indent);
    if (fn.isConstructor) {
        out << (fn.isPublic ? "public " : "private ") << "Constructor: " << fn.name << "(";
    } else if (fn.isMethod) {
        out << (fn.isPublic ? "public " : "private ") << "Method: "
            << typeRefToString(fn.returnType) << " " << fn.name << "(";
    } else {
        out << "FunctionDecl: " << typeRefToString(fn.returnType) << " " << fn.name << "(";
    }
    for (size_t i = 0; i < fn.params.size(); ++i) {
        if (i > 0) out << ", ";
        out << typeRefToString(fn.params[i].type) << " " << fn.params[i].name;
        if (fn.params[i].defaultVal) out << " = <default>";
    }
    out << ")\n";
    if (fn.body) {
        printStmt(fn.body.get(), out, indent + 1);
    }
}

void AstPrinter::printStmt(const Stmt* stmt, std::ostream& out, int indent) {
    if (!stmt) return;

    if (const auto* block = dynamic_cast<const BlockStmt*>(stmt)) {
        printIndent(out, indent);
        out << "Block\n";
        for (const auto& s : block->statements) {
            printStmt(s.get(), out, indent + 1);
        }
    } else if (const auto* decl = dynamic_cast<const VarDeclStmt*>(stmt)) {
        printIndent(out, indent);
        out << "VarDecl: " << typeRefToString(decl->type) << " " << decl->name << "\n";
        if (decl->initializer) {
            printExpr(decl->initializer.get(), out, indent + 1);
        }
        if (decl->hasCtorCall) {
            printIndent(out, indent + 1);
            out << "CtorArgs:\n";
            for (const auto& a : decl->ctorArgs) {
                printExpr(a.get(), out, indent + 2);
            }
        }
    } else if (const auto* adecl = dynamic_cast<const ArrayDeclStmt*>(stmt)) {
        printIndent(out, indent);
        out << "ArrayDecl: " << typeRefToString(adecl->type) << " " << adecl->name << "\n";
        if (adecl->sizeExpr) {
            printIndent(out, indent + 1);
            out << "Size:\n";
            printExpr(adecl->sizeExpr.get(), out, indent + 2);
        }
        if (adecl->hasInitList) {
            printIndent(out, indent + 1);
            out << "Elements:\n";
            for (const auto& el : adecl->elements) {
                printExpr(el.get(), out, indent + 2);
            }
        }
    } else if (const auto* assign = dynamic_cast<const AssignStmt*>(stmt)) {
        printIndent(out, indent);
        out << "Assign: " << assign->name << "\n";
        printExpr(assign->value.get(), out, indent + 1);
    } else if (const auto* mAssign = dynamic_cast<const MemberAssignStmt*>(stmt)) {
        printIndent(out, indent);
        out << "MemberAssign: ." << mAssign->member << "\n";
        printExpr(mAssign->object.get(), out, indent + 1);
        printExpr(mAssign->value.get(), out, indent + 1);
    } else if (const auto* iAssign = dynamic_cast<const IndexAssignStmt*>(stmt)) {
        printIndent(out, indent);
        out << "IndexAssign\n";
        printExpr(iAssign->array.get(), out, indent + 1);
        printExpr(iAssign->index.get(), out, indent + 1);
        printExpr(iAssign->value.get(), out, indent + 1);
    } else if (const auto* ifStmt = dynamic_cast<const IfStmt*>(stmt)) {
        printIndent(out, indent);
        out << "If\n";
        printIndent(out, indent + 1);
        out << "Condition:\n";
        printExpr(ifStmt->condition.get(), out, indent + 2);
        printIndent(out, indent + 1);
        out << "Then:\n";
        printStmt(ifStmt->thenBranch.get(), out, indent + 2);
        if (ifStmt->elseBranch) {
            printIndent(out, indent + 1);
            out << "Else:\n";
            printStmt(ifStmt->elseBranch.get(), out, indent + 2);
        }
    } else if (const auto* whileStmt = dynamic_cast<const WhileStmt*>(stmt)) {
        printIndent(out, indent);
        out << "While\n";
        printIndent(out, indent + 1);
        out << "Condition:\n";
        printExpr(whileStmt->condition.get(), out, indent + 2);
        printIndent(out, indent + 1);
        out << "Body:\n";
        printStmt(whileStmt->body.get(), out, indent + 2);
    } else if (const auto* doStmt = dynamic_cast<const DoWhileStmt*>(stmt)) {
        printIndent(out, indent);
        out << "DoWhile\n";
        printIndent(out, indent + 1);
        out << "Body:\n";
        printStmt(doStmt->body.get(), out, indent + 2);
        printIndent(out, indent + 1);
        out << "Condition:\n";
        printExpr(doStmt->condition.get(), out, indent + 2);
    } else if (const auto* forStmt = dynamic_cast<const ForStmt*>(stmt)) {
        printIndent(out, indent);
        out << "For\n";
        if (forStmt->init) {
            printIndent(out, indent + 1);
            out << "Init:\n";
            printStmt(forStmt->init.get(), out, indent + 2);
        }
        if (forStmt->condition) {
            printIndent(out, indent + 1);
            out << "Condition:\n";
            printExpr(forStmt->condition.get(), out, indent + 2);
        }
        if (forStmt->increment) {
            printIndent(out, indent + 1);
            out << "Increment:\n";
            printStmt(forStmt->increment.get(), out, indent + 2);
        }
        printIndent(out, indent + 1);
        out << "Body:\n";
        printStmt(forStmt->body.get(), out, indent + 2);
    } else if (const auto* swStmt = dynamic_cast<const SwitchStmt*>(stmt)) {
        printIndent(out, indent);
        out << "Switch\n";
        printIndent(out, indent + 1);
        out << "Discriminant:\n";
        printExpr(swStmt->discriminant.get(), out, indent + 2);
        for (const auto& c : swStmt->cases) {
            printIndent(out, indent + 1);
            out << "Case:\n";
            printExpr(c.test.get(), out, indent + 2);
            for (const auto& cs : c.stmts) {
                printStmt(cs.get(), out, indent + 2);
            }
        }
        if (swStmt->hasDefault) {
            printIndent(out, indent + 1);
            out << "Default:\n";
            for (const auto& ds : swStmt->defaultStmts) {
                printStmt(ds.get(), out, indent + 2);
            }
        }
    } else if (dynamic_cast<const BreakStmt*>(stmt)) {
        printIndent(out, indent);
        out << "Break\n";
    } else if (dynamic_cast<const ContinueStmt*>(stmt)) {
        printIndent(out, indent);
        out << "Continue\n";
    } else if (const auto* ret = dynamic_cast<const ReturnStmt*>(stmt)) {
        printIndent(out, indent);
        out << "Return\n";
        if (ret->value) {
            printExpr(ret->value.get(), out, indent + 1);
        }
    } else if (const auto* pr = dynamic_cast<const PrintStmt*>(stmt)) {
        printIndent(out, indent);
        out << "Print\n";
        printExpr(pr->value.get(), out, indent + 1);
    } else if (const auto* coutStmt = dynamic_cast<const CoutStmt*>(stmt)) {
        printIndent(out, indent);
        out << "Cout\n";
        for (const auto& item : coutStmt->items) {
            if (item) {
                printExpr(item.get(), out, indent + 1);
            } else {
                printIndent(out, indent + 1);
                out << "Endl\n";
            }
        }
    } else if (const auto* cinStmt = dynamic_cast<const CinStmt*>(stmt)) {
        printIndent(out, indent);
        out << "Cin";
        for (const auto& t : cinStmt->targets) {
            out << " >> " << t.name;
        }
        out << "\n";
    } else if (const auto* exprStmt = dynamic_cast<const ExprStmt*>(stmt)) {
        printIndent(out, indent);
        out << "ExprStmt\n";
        printExpr(exprStmt->expr.get(), out, indent + 1);
    }
}

void AstPrinter::printExpr(const Expr* expr, std::ostream& out, int indent) {
    if (!expr) return;

    if (const auto* intLit = dynamic_cast<const IntLiteralExpr*>(expr)) {
        printIndent(out, indent);
        out << "IntLiteral(" << intLit->value << ")\n";
    } else if (const auto* dblLit = dynamic_cast<const DoubleLiteralExpr*>(expr)) {
        printIndent(out, indent);
        out << "DoubleLiteral(" << dblLit->value << ")\n";
    } else if (const auto* boolLit = dynamic_cast<const BoolLiteralExpr*>(expr)) {
        printIndent(out, indent);
        out << "BoolLiteral(" << (boolLit->value ? "true" : "false") << ")\n";
    } else if (const auto* strLit = dynamic_cast<const StringLiteralExpr*>(expr)) {
        printIndent(out, indent);
        out << "StringLiteral(\"" << strLit->value << "\")\n";
    } else if (const auto* var = dynamic_cast<const VarExpr*>(expr)) {
        printIndent(out, indent);
        out << "Var(" << var->name << ")\n";
    } else if (dynamic_cast<const ThisExpr*>(expr)) {
        printIndent(out, indent);
        out << "This\n";
    } else if (const auto* unary = dynamic_cast<const UnaryExpr*>(expr)) {
        printIndent(out, indent);
        out << "Unary(" << unary->op << ")\n";
        printExpr(unary->operand.get(), out, indent + 1);
    } else if (const auto* upd = dynamic_cast<const UpdateExpr*>(expr)) {
        printIndent(out, indent);
        out << "Update(" << (upd->isPrefix ? "pre " : "post ") << upd->op << ")\n";
        printExpr(upd->target.get(), out, indent + 1);
    } else if (const auto* tern = dynamic_cast<const TernaryExpr*>(expr)) {
        printIndent(out, indent);
        out << "Ternary(?:)\n";
        printExpr(tern->condition.get(), out, indent + 1);
        printExpr(tern->thenExpr.get(), out, indent + 1);
        printExpr(tern->elseExpr.get(), out, indent + 1);
    } else if (const auto* bin = dynamic_cast<const BinaryExpr*>(expr)) {
        printIndent(out, indent);
        out << "Binary(" << bin->op << ")\n";
        printExpr(bin->left.get(), out, indent + 1);
        printExpr(bin->right.get(), out, indent + 1);
    } else if (const auto* idx = dynamic_cast<const IndexExpr*>(expr)) {
        printIndent(out, indent);
        out << "Index\n";
        printExpr(idx->array.get(), out, indent + 1);
        printExpr(idx->index.get(), out, indent + 1);
    } else if (const auto* call = dynamic_cast<const CallExpr*>(expr)) {
        printIndent(out, indent);
        out << "Call(" << call->callee << ")\n";
        for (const auto& arg : call->args) {
            printExpr(arg.get(), out, indent + 1);
        }
    } else if (const auto* mem = dynamic_cast<const MemberAccessExpr*>(expr)) {
        printIndent(out, indent);
        out << "MemberAccess(." << mem->member << ")\n";
        printExpr(mem->object.get(), out, indent + 1);
    } else if (const auto* mcall = dynamic_cast<const MethodCallExpr*>(expr)) {
        printIndent(out, indent);
        out << "MethodCall(." << mcall->method << ")\n";
        printExpr(mcall->object.get(), out, indent + 1);
        for (const auto& arg : mcall->args) {
            printExpr(arg.get(), out, indent + 1);
        }
    }
}
