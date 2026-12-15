#ifndef CFG_IR_H
#define CFG_IR_H

#include "ast.h"
#include <string>
#include <unordered_map>
#include <vector>

struct CfgOp {
    std::string op; // const, mov, unary, binop, to_bool, new_obj, new_arr, arr_get, arr_set, len, get_field, set_field, call, vcall, out, out_nl, in_read
    std::string dest;
    std::string src;
    std::string left;
    std::string right;
    std::string uop;
    std::string bop;
    bool isDouble = false;

    // const
    std::string vtype; // int, double, bool, string
    int intVal = 0;
    double doubleVal = 0.0;
    bool boolVal = false;
    std::string strVal;

    // object / array / member
    std::string cls;
    std::string field;
    std::string obj;
    std::string arr;
    std::string idx;
    std::string elemKind;
    std::string sizeReg;
    std::vector<std::string> elemRegs;

    // call / vcall
    std::string callee;
    std::string method;
    std::vector<std::string> args;

    // out
    bool nl = false;

    int line = 0;
};

struct CfgTerminator {
    std::string kind; // "br", "cbr", "ret"
    std::string target;
    std::string cond;
    std::string t;
    std::string f;
    std::string src;
    int line = 0;
    bool present = false;
};

struct BasicBlock {
    std::string label;
    std::vector<CfgOp> ops;
    CfgTerminator terminator;
};

struct CfgFunction {
    std::string name;
    TypeRef returnType = TypeRef::makeVoid();
    std::string ownerClass;
    bool isConstructor = false;
    std::vector<std::string> params;
    std::unordered_map<std::string, BasicBlock> blocks;
    std::vector<std::string> blockOrder;
};

struct CfgClassMeta {
    std::string name;
    std::string baseClass;
    std::vector<std::string> fields;
    std::unordered_map<std::string, TypeRef> fieldTypes;
    std::unordered_map<std::string, std::string> vtable;
    std::string ctorName;
    const std::vector<Param>* ctorParams = nullptr;
};

struct CfgProgram {
    std::unordered_map<std::string, CfgClassMeta> classes;
    std::vector<std::string> classOrder;
    std::unordered_map<std::string, CfgFunction> functions;
    std::vector<std::string> functionOrder;
};

class CfgIrGenerator {
public:
    CfgProgram generate(const Program& program);

private:
    struct SlotEntry {
        std::string slot;
        TypeRef type;
    };
    struct LoopCtx {
        std::string contLabel;
        std::string brkLabel;
    };

    std::unordered_map<std::string, CfgClassMeta> classes_;
    std::vector<std::string> classOrder_;
    std::unordered_map<std::string, CfgFunction> functions_;
    std::vector<std::string> functionOrder_;
    std::unordered_map<std::string, const std::vector<Param>*> fnParamDefs_;

    CfgFunction* curFn_ = nullptr;
    std::string curBBLabel_;
    std::string curOwner_;
    std::vector<std::unordered_map<std::string, SlotEntry>> scopes_;
    std::unordered_map<std::string, int> slotCounts_;
    int tempId_ = 0;
    int blockId_ = 0;
    std::vector<LoopCtx> loopStack_;
    std::vector<std::string> breakStack_;

    BasicBlock* curBB();
    std::string newTemp();
    std::string newBlock(const std::string& prefix);
    void switchTo(const std::string& label);
    void emit(const CfgOp& op);
    void terminate(const CfgTerminator& term);

    void pushScope();
    void popScope();
    std::string declareSlot(const std::string& name, const TypeRef& type);
    const SlotEntry* lookupSlot(const std::string& name) const;

    void compileFn(const FunctionDecl& fn, const std::string& fullName, const std::string& ownerClass);
    std::vector<std::string> fillDefaultArgs(const std::vector<Param>* paramDefs, const std::vector<ExprPtr>& argExprs);
    void compileStmt(const Stmt* stmt);
    std::string compileExpr(const Expr* expr);
};

std::string formatCfgOp(const CfgOp& op);
std::string formatCfgTerminator(const CfgTerminator& t);
std::string formatCfg(const CfgProgram& cfg);

#endif // CFG_IR_H
