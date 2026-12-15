#ifndef SEMANTIC_H
#define SEMANTIC_H

#include "ast.h"
#include "diagnostic.h"
#include <iostream>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

class SemanticError : public std::runtime_error {
public:
    int line;
    int column;
    int length;
    std::string code;
    std::string hint;
    SemanticError(const std::string& msg, int line, int column,
                  const std::string& code = "E0300", int length = 1, const std::string& hint = "")
        : std::runtime_error(msg), line(line), column(column), length(length), code(code), hint(hint) {}

    Diagnostic toDiagnostic() const {
        return Diagnostic{"error", "Semantic", code, what(), line, column, length, hint};
    }
};

struct VarSymbol {
    std::string name;
    TypeRef type;
    std::string kind; // "local", "param", "class", "field", "method", "constructor", "function"
    int line;
    int column;
    std::string scopeName;
    std::string visibility;
    bool used = false;
};

struct FunctionSignature {
    std::string name;
    TypeRef returnType;
    std::vector<TypeRef> paramTypes;
    std::vector<bool> paramHasDefault;
    bool isPublic = true;
    bool isConstructor = false;
    std::string ownerClass;
    int line = 0;
};

struct FieldInfo {
    std::string name;
    TypeRef type;
    bool isPublic;
    std::string ownerClass;
    int offset;
    int line;
};

struct ClassInfo {
    std::string name;
    std::string baseClass;
    int line = 0;
    std::vector<FieldInfo> fields;
    std::unordered_map<std::string, FieldInfo> fieldMap;
    std::unordered_map<std::string, FunctionSignature> methods;
    FunctionSignature constructor;
    bool hasConstructor = false;
};

class SemanticAnalyzer {
public:
    void analyze(const Program& program);
    void dumpSymbolTable(std::ostream& out = std::cout) const;

    const std::vector<Diagnostic>& warnings() const { return warnings_; }
    const std::vector<VarSymbol>& symbols() const { return recordedSymbols_; }

private:
    std::unordered_map<std::string, ClassInfo> classes_;
    std::unordered_map<std::string, FunctionSignature> functions_;
    std::vector<std::unordered_map<std::string, VarSymbol>> scopes_;
    std::vector<std::string> scopeLabels_;
    std::vector<VarSymbol> recordedSymbols_;
    std::vector<Diagnostic> warnings_;
    const FunctionDecl* currentFunction_ = nullptr;
    std::string currentClass_;
    int loopDepth_ = 0;
    int switchDepth_ = 0;

    void pushScope(const std::string& label);
    void popScope(bool checkUnused);
    void warn(const std::string& code, const std::string& msg, int line, int col, const std::string& hint = "");
    void declareVar(const std::string& name, const TypeRef& type, const std::string& kind,
                    int line, int col, const std::string& visibility = "local");
    VarSymbol* lookupVar(const std::string& name, bool markUsed);
    SemanticError error(int line, int col, const std::string& code, const std::string& msg,
                        int length = 1, const std::string& hint = "") const;

    void validateTypeExists(const TypeRef& type, int line, int col) const;
    void buildClassHierarchy(const Program& program);
    const FieldInfo* resolveField(const std::string& className, const std::string& fieldName) const;
    const FunctionSignature* resolveMethod(const std::string& className, const std::string& methodName) const;
    bool isSameOrDerived(const std::string& derived, const std::string& base) const;
    bool canAccess(bool isPublic, const std::string& ownerClass) const;
    void checkMemberAccess(bool isPublic, const std::string& ownerClass, const std::string& memberName,
                           int line, int col, const std::string& code) const;
    void assertAssignable(const TypeRef& expected, const TypeRef& actual,
                          int line, int col, const std::string& ctx) const;
    void checkCallArgs(const FunctionSignature& sig, const std::vector<ExprPtr>& args,
                       const std::string& label, int line, int col);

    void analyzeFunction(const FunctionDecl& fn, const std::string& scopeLabel);
    void analyzeBlockStatements(const std::vector<StmtPtr>& statements);
    void analyzeStmt(const Stmt* stmt);
    TypeRef analyzeExpr(const Expr* expr);
    TypeRef inferExpr(const Expr* expr);
};

#endif // SEMANTIC_H
