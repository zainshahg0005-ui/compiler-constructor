#ifndef CODEGEN_H
#define CODEGEN_H

#include "ast.h"
#include "bytecode.h"
#include <string>
#include <unordered_map>
#include <vector>

class CodeGenerator {
public:
    BytecodeProgram generate(const Program& program);

private:
    struct CodegenClassInfo {
        int classId = -1;
        std::string name;
        std::string baseClass;
        int fieldCount = 0;
        std::unordered_map<std::string, int> fieldOffsets;
        std::unordered_map<std::string, TypeRef> fieldTypes;
        std::vector<TypeRef> orderedFieldTypes;
        std::vector<std::string> orderedFieldNames;
        int ctorFuncIndex = -1;
        const std::vector<Param>* ctorParams = nullptr;
    };

    struct LoopContext {
        std::vector<int> breakJumps;
        std::vector<int> continueJumps;
    };

    std::unordered_map<std::string, int> functionIndices_;
    std::unordered_map<std::string, const std::vector<Param>*> functionParams_;
    std::unordered_map<std::string, CodegenClassInfo> classes_;
    std::unordered_map<std::string, int> methodIds_;
    std::unordered_map<std::string, int> stringIndices_;
    std::vector<std::unordered_map<std::string, int>> localScopes_;
    std::vector<std::unordered_map<std::string, TypeRef>> localTypes_;
    std::vector<std::string> currentLocalNames_;
    std::vector<LoopContext> loopStack_;
    std::vector<std::vector<int>> breakOnlyStack_;
    enum class BreakScopeKind { LOOP, SWITCH };
    std::vector<BreakScopeKind> breakScopeKinds_;
    std::string currentClass_;
    int nextLocalSlot_ = 0;

    void pushScope();
    void popScope();
    int declareLocal(const std::string& name, const TypeRef& type);
    int resolveLocal(const std::string& name) const;
    TypeRef resolveLocalType(const std::string& name) const;
    bool hasLocal(const std::string& name) const;
    TypeRef inferExprType(const Expr* expr) const;

    int getOrCreateMethodId(const std::string& methodName, BytecodeProgram& prog);
    int internString(const std::string& str, BytecodeProgram& prog);
    int internDouble(double val, BytecodeProgram& prog);
    int emit(CompiledFunction& fn, OpCode op, int operand, int line);
    void emitDefaultValue(CompiledFunction& fn, const TypeRef& type, BytecodeProgram& prog, int line);
    void patchJump(CompiledFunction& fn, int jumpIndex, int target);
    void patchLoopJumps(CompiledFunction& fn, const LoopContext& ctx, int continueTarget, int breakTarget);
    void compileArgsWithDefaults(const std::vector<ExprPtr>& args, const std::vector<Param>* paramDefs,
                                 CompiledFunction& fn, BytecodeProgram& prog);

    void buildClassMetadata(const Program& program, BytecodeProgram& prog);
    void compileFunction(const FunctionDecl& decl, CompiledFunction& outFn, BytecodeProgram& prog);
    void compileBlock(const BlockStmt& block, CompiledFunction& fn, BytecodeProgram& prog, bool createNewScope);
    void compileStmt(const Stmt* stmt, CompiledFunction& fn, BytecodeProgram& prog);
    void compileExpr(const Expr* expr, CompiledFunction& fn, BytecodeProgram& prog);
};

#endif // CODEGEN_H
