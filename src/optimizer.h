#ifndef OPTIMIZER_H
#define OPTIMIZER_H

#include "ast.h"
#include "cfg_ir.h"
#include <iostream>
#include <string>
#include <vector>

struct OptLogEntry {
    std::string pass;
    int line = 0;
    std::string detail;
};

struct OptStats {
    int beforeOps = 0;
    int afterOps = 0;
    int blocksRemoved = 0;
    int copiesFolded = 0;
};

class ConstantFolder {
public:
    void optimize(Program& program);
    OptStats optimizeCfg(CfgProgram& cfg);

    int foldedCount() const { return foldedCount_; }
    const std::vector<OptLogEntry>& logs() const { return logs_; }
    void dumpReport(const OptStats* stats = nullptr, std::ostream& out = std::cout) const;

private:
    int foldedCount_ = 0;
    std::vector<OptLogEntry> logs_;

    void log(const std::string& pass, int line, const std::string& detail);
    void optimizeStmt(StmtPtr& stmt);
    ExprPtr optimizeExpr(ExprPtr expr);
};

#endif // OPTIMIZER_H
