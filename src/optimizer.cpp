#include "optimizer.h"
#include <algorithm>
#include <queue>
#include <sstream>
#include <unordered_map>
#include <unordered_set>

void ConstantFolder::log(const std::string& pass, int line, const std::string& detail) {
    logs_.push_back(OptLogEntry{pass, line, detail});
}

static bool isConstNumber(const Expr* e) {
    return dynamic_cast<const IntLiteralExpr*>(e) != nullptr ||
           dynamic_cast<const DoubleLiteralExpr*>(e) != nullptr ||
           dynamic_cast<const BoolLiteralExpr*>(e) != nullptr;
}

static bool isConstDouble(const Expr* e) {
    return dynamic_cast<const DoubleLiteralExpr*>(e) != nullptr;
}

static double getConstDouble(const Expr* e) {
    if (const auto* il = dynamic_cast<const IntLiteralExpr*>(e)) return static_cast<double>(il->value);
    if (const auto* dl = dynamic_cast<const DoubleLiteralExpr*>(e)) return dl->value;
    if (const auto* bl = dynamic_cast<const BoolLiteralExpr*>(e)) return bl->value ? 1.0 : 0.0;
    return 0.0;
}

static int getConstInt(const Expr* e) {
    if (const auto* il = dynamic_cast<const IntLiteralExpr*>(e)) return il->value;
    if (const auto* dl = dynamic_cast<const DoubleLiteralExpr*>(e)) return static_cast<int>(dl->value);
    if (const auto* bl = dynamic_cast<const BoolLiteralExpr*>(e)) return bl->value ? 1 : 0;
    return 0;
}

static bool getConstTruth(const Expr* e) {
    if (const auto* il = dynamic_cast<const IntLiteralExpr*>(e)) return il->value != 0;
    if (const auto* dl = dynamic_cast<const DoubleLiteralExpr*>(e)) return dl->value != 0.0;
    if (const auto* bl = dynamic_cast<const BoolLiteralExpr*>(e)) return bl->value;
    return false;
}

void ConstantFolder::optimize(Program& program) {
    foldedCount_ = 0;
    logs_.clear();

    for (auto& cls : program.classes) {
        for (auto& m : cls->methods) {
            if (m->body) {
                StmtPtr bodyPtr = std::move(m->body);
                optimizeStmt(bodyPtr);
                m->body = std::unique_ptr<BlockStmt>(static_cast<BlockStmt*>(bodyPtr.release()));
            }
        }
    }
    for (auto& fn : program.functions) {
        if (fn->body) {
            StmtPtr bodyPtr = std::move(fn->body);
            optimizeStmt(bodyPtr);
            fn->body = std::unique_ptr<BlockStmt>(static_cast<BlockStmt*>(bodyPtr.release()));
        }
    }
}

void ConstantFolder::optimizeStmt(StmtPtr& stmt) {
    if (!stmt) return;

    if (auto* block = dynamic_cast<BlockStmt*>(stmt.get())) {
        std::vector<StmtPtr> kept;
        for (auto& s : block->statements) {
            optimizeStmt(s);
            if (s) kept.push_back(std::move(s));
        }
        block->statements = std::move(kept);
    } else if (auto* decl = dynamic_cast<VarDeclStmt*>(stmt.get())) {
        if (decl->initializer) decl->initializer = optimizeExpr(std::move(decl->initializer));
        for (auto& a : decl->ctorArgs) a = optimizeExpr(std::move(a));
    } else if (auto* adecl = dynamic_cast<ArrayDeclStmt*>(stmt.get())) {
        if (adecl->sizeExpr) adecl->sizeExpr = optimizeExpr(std::move(adecl->sizeExpr));
        for (auto& el : adecl->elements) el = optimizeExpr(std::move(el));
    } else if (auto* assign = dynamic_cast<AssignStmt*>(stmt.get())) {
        assign->value = optimizeExpr(std::move(assign->value));
    } else if (auto* mAssign = dynamic_cast<MemberAssignStmt*>(stmt.get())) {
        mAssign->object = optimizeExpr(std::move(mAssign->object));
        mAssign->value = optimizeExpr(std::move(mAssign->value));
    } else if (auto* iAssign = dynamic_cast<IndexAssignStmt*>(stmt.get())) {
        iAssign->array = optimizeExpr(std::move(iAssign->array));
        iAssign->index = optimizeExpr(std::move(iAssign->index));
        iAssign->value = optimizeExpr(std::move(iAssign->value));
    } else if (auto* ifStmt = dynamic_cast<IfStmt*>(stmt.get())) {
        ifStmt->condition = optimizeExpr(std::move(ifStmt->condition));
        optimizeStmt(ifStmt->thenBranch);
        if (ifStmt->elseBranch) optimizeStmt(ifStmt->elseBranch);

        if (isConstNumber(ifStmt->condition.get())) {
            int ln = ifStmt->line;
            int col = ifStmt->column;
            if (getConstTruth(ifStmt->condition.get())) {
                log("Dead-Branch Elimination", ln, "Collapsed always-true if branch");
                foldedCount_++;
                stmt = std::move(ifStmt->thenBranch);
            } else if (ifStmt->elseBranch) {
                log("Dead-Branch Elimination", ln, "Collapsed always-false if to else");
                foldedCount_++;
                stmt = std::move(ifStmt->elseBranch);
            } else {
                log("Dead-Branch Elimination", ln, "Eliminated always-false if");
                foldedCount_++;
                stmt = StmtPtr(new BlockStmt({}, ln, col));
            }
        }
    } else if (auto* whileStmt = dynamic_cast<WhileStmt*>(stmt.get())) {
        whileStmt->condition = optimizeExpr(std::move(whileStmt->condition));
        optimizeStmt(whileStmt->body);
        if (isConstNumber(whileStmt->condition.get()) && !getConstTruth(whileStmt->condition.get())) {
            int ln = whileStmt->line;
            int col = whileStmt->column;
            log("Dead-Loop Elimination", ln, "Removed while(false) dead loop");
            foldedCount_++;
            stmt = StmtPtr(new BlockStmt({}, ln, col));
        }
    } else if (auto* doStmt = dynamic_cast<DoWhileStmt*>(stmt.get())) {
        optimizeStmt(doStmt->body);
        doStmt->condition = optimizeExpr(std::move(doStmt->condition));
    } else if (auto* forStmt = dynamic_cast<ForStmt*>(stmt.get())) {
        if (forStmt->init) optimizeStmt(forStmt->init);
        if (forStmt->condition) forStmt->condition = optimizeExpr(std::move(forStmt->condition));
        if (forStmt->increment) optimizeStmt(forStmt->increment);
        optimizeStmt(forStmt->body);
    } else if (auto* swStmt = dynamic_cast<SwitchStmt*>(stmt.get())) {
        swStmt->discriminant = optimizeExpr(std::move(swStmt->discriminant));
        for (auto& c : swStmt->cases) {
            c.test = optimizeExpr(std::move(c.test));
            for (auto& cs : c.stmts) optimizeStmt(cs);
        }
        for (auto& ds : swStmt->defaultStmts) optimizeStmt(ds);
    } else if (auto* ret = dynamic_cast<ReturnStmt*>(stmt.get())) {
        if (ret->value) ret->value = optimizeExpr(std::move(ret->value));
    } else if (auto* pr = dynamic_cast<PrintStmt*>(stmt.get())) {
        pr->value = optimizeExpr(std::move(pr->value));
    } else if (auto* coutStmt = dynamic_cast<CoutStmt*>(stmt.get())) {
        for (auto& item : coutStmt->items) {
            if (item) item = optimizeExpr(std::move(item));
        }
    } else if (auto* es = dynamic_cast<ExprStmt*>(stmt.get())) {
        es->expr = optimizeExpr(std::move(es->expr));
    }
}

ExprPtr ConstantFolder::optimizeExpr(ExprPtr expr) {
    if (!expr) return nullptr;

    if (auto* unary = dynamic_cast<UnaryExpr*>(expr.get())) {
        unary->operand = optimizeExpr(std::move(unary->operand));
        if (isConstNumber(unary->operand.get())) {
            TypeRef savedType = expr->inferredType;
            if (unary->op == "-") {
                if (isConstDouble(unary->operand.get())) {
                    double v = -getConstDouble(unary->operand.get());
                    log("Constant Folding", expr->line, "Folded unary -double");
                    foldedCount_++;
                    auto res = ExprPtr(new DoubleLiteralExpr(v, expr->line, expr->column));
                    res->inferredType = savedType;
                    return res;
                } else {
                    int v = -getConstInt(unary->operand.get());
                    log("Constant Folding", expr->line, "Folded -" + std::to_string(-v) + " -> " + std::to_string(v));
                    foldedCount_++;
                    auto res = ExprPtr(new IntLiteralExpr(v, expr->line, expr->column));
                    res->inferredType = savedType;
                    return res;
                }
            } else if (unary->op == "!") {
                bool v = !getConstTruth(unary->operand.get());
                log("Constant Folding", expr->line, std::string("Folded !const -> ") + (v ? "true" : "false"));
                foldedCount_++;
                auto res = ExprPtr(new BoolLiteralExpr(v, expr->line, expr->column));
                res->inferredType = savedType;
                return res;
            }
        }
        return expr;
    }

    if (auto* tern = dynamic_cast<TernaryExpr*>(expr.get())) {
        tern->condition = optimizeExpr(std::move(tern->condition));
        tern->thenExpr = optimizeExpr(std::move(tern->thenExpr));
        tern->elseExpr = optimizeExpr(std::move(tern->elseExpr));
        if (isConstNumber(tern->condition.get())) {
            log("Constant Folding", expr->line, "Collapsed constant ternary expression");
            foldedCount_++;
            return getConstTruth(tern->condition.get())
                ? std::move(tern->thenExpr)
                : std::move(tern->elseExpr);
        }
        return expr;
    }

    if (auto* bin = dynamic_cast<BinaryExpr*>(expr.get())) {
        bin->left = optimizeExpr(std::move(bin->left));
        bin->right = optimizeExpr(std::move(bin->right));
        const std::string& op = bin->op;
        TypeRef savedType = expr->inferredType;

        if (op == "&&" && isConstNumber(bin->left.get()) && !getConstTruth(bin->left.get())) {
            log("Constant Folding", expr->line, "Short-circuit folded false && ... -> false");
            foldedCount_++;
            auto res = ExprPtr(new BoolLiteralExpr(false, expr->line, expr->column));
            res->inferredType = savedType;
            return res;
        }
        if (op == "||" && isConstNumber(bin->left.get()) && getConstTruth(bin->left.get())) {
            log("Constant Folding", expr->line, "Short-circuit folded true || ... -> true");
            foldedCount_++;
            auto res = ExprPtr(new BoolLiteralExpr(true, expr->line, expr->column));
            res->inferredType = savedType;
            return res;
        }

        if (op == "+") {
            auto* ls = dynamic_cast<StringLiteralExpr*>(bin->left.get());
            auto* rs = dynamic_cast<StringLiteralExpr*>(bin->right.get());
            if (ls && rs) {
                log("Constant Folding", expr->line,
                    "Concatenated \"" + ls->value + "\" + \"" + rs->value + "\"");
                foldedCount_++;
                auto res = ExprPtr(new StringLiteralExpr(ls->value + rs->value, expr->line, expr->column));
                res->inferredType = savedType;
                return res;
            }
        }

        if (isConstNumber(bin->left.get()) && isConstNumber(bin->right.get())) {
            bool isDbl = isConstDouble(bin->left.get()) || isConstDouble(bin->right.get());
            double ld = getConstDouble(bin->left.get());
            double rd = getConstDouble(bin->right.get());
            int li = getConstInt(bin->left.get());
            int ri = getConstInt(bin->right.get());

            if ((op == "/" || op == "%") && (isDbl ? (rd == 0.0) : (ri == 0))) {
                return expr;
            }

            if (op == "==" || op == "!=" || op == "<" || op == "<=" ||
                op == ">" || op == ">=" || op == "&&" || op == "||") {
                bool bval = false;
                if (op == "==") bval = isDbl ? (ld == rd) : (li == ri);
                else if (op == "!=") bval = isDbl ? (ld != rd) : (li != ri);
                else if (op == "<") bval = isDbl ? (ld < rd) : (li < ri);
                else if (op == "<=") bval = isDbl ? (ld <= rd) : (li <= ri);
                else if (op == ">") bval = isDbl ? (ld > rd) : (li > ri);
                else if (op == ">=") bval = isDbl ? (ld >= rd) : (li >= ri);
                else if (op == "&&") bval = getConstTruth(bin->left.get()) && getConstTruth(bin->right.get());
                else if (op == "||") bval = getConstTruth(bin->left.get()) || getConstTruth(bin->right.get());

                log("Constant Folding", expr->line, std::string("Folded comparison/logic -> ") + (bval ? "true" : "false"));
                foldedCount_++;
                auto res = ExprPtr(new BoolLiteralExpr(bval, expr->line, expr->column));
                res->inferredType = savedType;
                return res;
            }

            if (isDbl) {
                double val = 0.0;
                if (op == "+") val = ld + rd;
                else if (op == "-") val = ld - rd;
                else if (op == "*") val = ld * rd;
                else if (op == "/") val = ld / rd;
                else return expr;

                std::ostringstream oss;
                oss << "Folded " << ld << " " << op << " " << rd << " -> " << val;
                log("Constant Folding", expr->line, oss.str());
                foldedCount_++;
                auto res = ExprPtr(new DoubleLiteralExpr(val, expr->line, expr->column));
                res->inferredType = savedType;
                return res;
            } else {
                int val = 0;
                if (op == "+") val = li + ri;
                else if (op == "-") val = li - ri;
                else if (op == "*") val = li * ri;
                else if (op == "/") val = li / ri;
                else if (op == "%") val = li % ri;
                else return expr;

                log("Constant Folding", expr->line,
                    "Folded " + std::to_string(li) + " " + op + " " + std::to_string(ri) +
                    " -> " + std::to_string(val));
                foldedCount_++;
                auto res = ExprPtr(new IntLiteralExpr(val, expr->line, expr->column));
                res->inferredType = savedType;
                return res;
            }
        }

        // Algebraic Simplification
        if (op == "+" && isConstNumber(bin->right.get()) && getConstDouble(bin->right.get()) == 0.0) {
            log("Algebraic Simplification", expr->line, "Simplified <expr> + 0 -> <expr>");
            foldedCount_++;
            return std::move(bin->left);
        }
        if (op == "+" && isConstNumber(bin->left.get()) && getConstDouble(bin->left.get()) == 0.0) {
            log("Algebraic Simplification", expr->line, "Simplified 0 + <expr> -> <expr>");
            foldedCount_++;
            return std::move(bin->right);
        }
        if (op == "-" && isConstNumber(bin->right.get()) && getConstDouble(bin->right.get()) == 0.0) {
            log("Algebraic Simplification", expr->line, "Simplified <expr> - 0 -> <expr>");
            foldedCount_++;
            return std::move(bin->left);
        }
        if (op == "*" && isConstNumber(bin->right.get()) && getConstDouble(bin->right.get()) == 1.0) {
            log("Algebraic Simplification", expr->line, "Simplified <expr> * 1 -> <expr>");
            foldedCount_++;
            return std::move(bin->left);
        }
        if (op == "*" && isConstNumber(bin->left.get()) && getConstDouble(bin->left.get()) == 1.0) {
            log("Algebraic Simplification", expr->line, "Simplified 1 * <expr> -> <expr>");
            foldedCount_++;
            return std::move(bin->right);
        }
        return expr;
    }

    if (auto* idx = dynamic_cast<IndexExpr*>(expr.get())) {
        idx->array = optimizeExpr(std::move(idx->array));
        idx->index = optimizeExpr(std::move(idx->index));
    } else if (auto* call = dynamic_cast<CallExpr*>(expr.get())) {
        for (auto& a : call->args) a = optimizeExpr(std::move(a));
    } else if (auto* mem = dynamic_cast<MemberAccessExpr*>(expr.get())) {
        mem->object = optimizeExpr(std::move(mem->object));
    } else if (auto* mc = dynamic_cast<MethodCallExpr*>(expr.get())) {
        mc->object = optimizeExpr(std::move(mc->object));
        for (auto& a : mc->args) a = optimizeExpr(std::move(a));
    }

    return expr;
}

OptStats ConstantFolder::optimizeCfg(CfgProgram& cfg) {
    OptStats stats;

    for (const auto& fname : cfg.functionOrder) {
        CfgFunction& fn = cfg.functions[fname];
        for (const auto& lbl : fn.blockOrder) {
            stats.beforeOps += static_cast<int>(fn.blocks[lbl].ops.size());
        }

        // Pass A: Unreachable Basic Block Elimination (BFS from entry)
        std::unordered_set<std::string> reachable;
        std::queue<std::string> q;
        q.push("entry");
        while (!q.empty()) {
            std::string cur = q.front();
            q.pop();
            if (reachable.count(cur) || fn.blocks.find(cur) == fn.blocks.end()) continue;
            reachable.insert(cur);
            const CfgTerminator& t = fn.blocks[cur].terminator;
            if (!t.present) continue;
            if (t.kind == "br" && !t.target.empty()) q.push(t.target);
            else if (t.kind == "cbr") {
                if (!t.t.empty()) q.push(t.t);
                if (!t.f.empty()) q.push(t.f);
            }
        }

        int origCount = static_cast<int>(fn.blockOrder.size());
        std::vector<std::string> newOrder;
        for (const auto& lbl : fn.blockOrder) {
            if (reachable.count(lbl)) newOrder.push_back(lbl);
            else fn.blocks.erase(lbl);
        }
        fn.blockOrder = std::move(newOrder);
        int pruned = origCount - static_cast<int>(fn.blockOrder.size());
        if (pruned > 0) {
            stats.blocksRemoved += pruned;
            log("CFG Dead-Block Pruning", 0,
                "Removed " + std::to_string(pruned) + " unreachable block(s) in @" + fname);
        }

        // Pass B: Local Temp Copy Propagation & Dead Temp Elimination
        for (const auto& lbl : fn.blockOrder) {
            BasicBlock& bb = fn.blocks[lbl];
            std::unordered_map<std::string, std::string> aliases;
            auto rewrite = [&](std::string& reg) {
                if (!reg.empty()) {
                    auto it = aliases.find(reg);
                    if (it != aliases.end()) reg = it->second;
                }
            };

            for (auto& op : bb.ops) {
                rewrite(op.src);
                rewrite(op.left);
                rewrite(op.right);
                rewrite(op.arr);
                rewrite(op.idx);
                rewrite(op.obj);
                rewrite(op.sizeReg);
                for (auto& a : op.args) rewrite(a);
                for (auto& er : op.elemRegs) rewrite(er);

                if (op.op == "mov" && op.dest.rfind("%t", 0) == 0 && op.src.rfind("$", 0) != 0) {
                    aliases[op.dest] = op.src;
                }
            }
            if (bb.terminator.present) {
                rewrite(bb.terminator.cond);
                rewrite(bb.terminator.src);
            }
        }

        std::unordered_set<std::string> usedTemps;
        for (const auto& lbl : fn.blockOrder) {
            const BasicBlock& bb = fn.blocks[lbl];
            for (const auto& op : bb.ops) {
                if (!op.src.empty()) usedTemps.insert(op.src);
                if (!op.left.empty()) usedTemps.insert(op.left);
                if (!op.right.empty()) usedTemps.insert(op.right);
                if (!op.arr.empty()) usedTemps.insert(op.arr);
                if (!op.idx.empty()) usedTemps.insert(op.idx);
                if (!op.obj.empty()) usedTemps.insert(op.obj);
                if (!op.sizeReg.empty()) usedTemps.insert(op.sizeReg);
                for (const auto& a : op.args) usedTemps.insert(a);
                for (const auto& er : op.elemRegs) usedTemps.insert(er);
            }
            if (bb.terminator.present) {
                if (!bb.terminator.cond.empty()) usedTemps.insert(bb.terminator.cond);
                if (!bb.terminator.src.empty()) usedTemps.insert(bb.terminator.src);
            }
        }

        for (const auto& lbl : fn.blockOrder) {
            BasicBlock& bb = fn.blocks[lbl];
            int origLen = static_cast<int>(bb.ops.size());
            std::vector<CfgOp> kept;
            for (auto& op : bb.ops) {
                if ((op.op == "mov" || op.op == "const") &&
                    op.dest.rfind("%t", 0) == 0 &&
                    usedTemps.find(op.dest) == usedTemps.end()) {
                    continue;
                }
                kept.push_back(std::move(op));
            }
            bb.ops = std::move(kept);
            stats.copiesFolded += origLen - static_cast<int>(bb.ops.size());
            stats.afterOps += static_cast<int>(bb.ops.size());
        }
    }

    if (stats.copiesFolded > 0) {
        log("IR Dead-Temp & Copy DCE", 0,
            "Eliminated " + std::to_string(stats.copiesFolded) + " redundant IR move/const op(s)");
    }

    return stats;
}

void ConstantFolder::dumpReport(const OptStats* stats, std::ostream& out) const {
    out << "=== Optimization Passes (-O2) ===\n";
    if (stats) {
        out << "CFG IR Ops: " << stats->beforeOps << " -> " << stats->afterOps
            << " (blocks pruned: " << stats->blocksRemoved
            << ", dead ops removed: " << stats->copiesFolded << ")\n";
    }
    if (logs_.empty()) {
        out << "  (No transformations applied)\n";
        return;
    }
    for (const auto& e : logs_) {
        out << "  [" << e.pass << "]";
        if (e.line > 0) out << " (line " << e.line << ")";
        out << " " << e.detail << "\n";
    }
}
