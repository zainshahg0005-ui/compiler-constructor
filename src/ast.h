#ifndef AST_H
#define AST_H

#include <iostream>
#include <memory>
#include <string>
#include <vector>

enum class DataType {
    INT,
    DOUBLE,
    BOOL,
    VOID,
    STRING,
    CLASS,
    ARRAY
};

struct TypeRef {
    DataType kind = DataType::INT;
    std::string className; // only used when kind == DataType::CLASS
    std::shared_ptr<TypeRef> elemType; // only used when kind == DataType::ARRAY

    static TypeRef makeInt() { return TypeRef{DataType::INT, "", nullptr}; }
    static TypeRef makeDouble() { return TypeRef{DataType::DOUBLE, "", nullptr}; }
    static TypeRef makeBool() { return TypeRef{DataType::BOOL, "", nullptr}; }
    static TypeRef makeVoid() { return TypeRef{DataType::VOID, "", nullptr}; }
    static TypeRef makeString() { return TypeRef{DataType::STRING, "", nullptr}; }
    static TypeRef makeClass(const std::string& name) { return TypeRef{DataType::CLASS, name, nullptr}; }
    static TypeRef makeArray(const TypeRef& elem) {
        return TypeRef{DataType::ARRAY, "", std::make_shared<TypeRef>(elem)};
    }

    bool operator==(const TypeRef& other) const {
        if (kind != other.kind) return false;
        if (kind == DataType::CLASS) return className == other.className;
        if (kind == DataType::ARRAY) {
            if (!elemType && !other.elemType) return true;
            if (!elemType || !other.elemType) return false;
            return *elemType == *other.elemType;
        }
        return true;
    }
    bool operator!=(const TypeRef& other) const { return !(*this == other); }
};

inline bool isNumericType(const TypeRef& t) {
    return t.kind == DataType::INT || t.kind == DataType::DOUBLE || t.kind == DataType::BOOL;
}

inline std::string typeRefToString(const TypeRef& type) {
    switch (type.kind) {
        case DataType::INT:    return "int";
        case DataType::DOUBLE: return "double";
        case DataType::BOOL:   return "bool";
        case DataType::VOID:   return "void";
        case DataType::STRING: return "string";
        case DataType::CLASS:  return type.className;
        case DataType::ARRAY:  return (type.elemType ? typeRefToString(*type.elemType) : "unknown") + "[]";
    }
    return "unknown";
}

// ============================================================================
// Expressions
// ============================================================================

struct Expr {
    int line;
    int column;
    mutable TypeRef inferredType = TypeRef::makeVoid();
    explicit Expr(int l = 0, int c = 0) : line(l), column(c) {}
    virtual ~Expr() = default;
};

using ExprPtr = std::unique_ptr<Expr>;

struct IntLiteralExpr : public Expr {
    int value;
    IntLiteralExpr(int val, int l, int c) : Expr(l, c), value(val) {
        inferredType = TypeRef::makeInt();
    }
};

struct DoubleLiteralExpr : public Expr {
    double value;
    DoubleLiteralExpr(double val, int l, int c) : Expr(l, c), value(val) {
        inferredType = TypeRef::makeDouble();
    }
};

struct BoolLiteralExpr : public Expr {
    bool value;
    BoolLiteralExpr(bool val, int l, int c) : Expr(l, c), value(val) {
        inferredType = TypeRef::makeBool();
    }
};

struct StringLiteralExpr : public Expr {
    std::string value;
    StringLiteralExpr(const std::string& val, int l, int c) : Expr(l, c), value(val) {
        inferredType = TypeRef::makeString();
    }
};

struct VarExpr : public Expr {
    std::string name;
    VarExpr(const std::string& n, int l, int c) : Expr(l, c), name(n) {}
};

struct ThisExpr : public Expr {
    ThisExpr(int l, int c) : Expr(l, c) {}
};

struct UnaryExpr : public Expr {
    std::string op; // "-" or "!"
    ExprPtr operand;
    UnaryExpr(const std::string& o, ExprPtr expr, int l, int c)
        : Expr(l, c), op(o), operand(std::move(expr)) {}
};

struct UpdateExpr : public Expr {
    std::string op; // "++" or "--"
    ExprPtr target;
    bool isPrefix;
    UpdateExpr(const std::string& o, ExprPtr t, bool prefix, int l, int c)
        : Expr(l, c), op(o), target(std::move(t)), isPrefix(prefix) {}
};

struct TernaryExpr : public Expr {
    ExprPtr condition;
    ExprPtr thenExpr;
    ExprPtr elseExpr;
    TernaryExpr(ExprPtr cond, ExprPtr t, ExprPtr e, int l, int c)
        : Expr(l, c), condition(std::move(cond)), thenExpr(std::move(t)), elseExpr(std::move(e)) {}
};

struct BinaryExpr : public Expr {
    std::string op; // +, -, *, /, %, ==, !=, <, >, <=, >=, &&, ||
    ExprPtr left;
    ExprPtr right;
    BinaryExpr(const std::string& o, ExprPtr lhs, ExprPtr rhs, int l, int c)
        : Expr(l, c), op(o), left(std::move(lhs)), right(std::move(rhs)) {}
};

struct IndexExpr : public Expr {
    ExprPtr array;
    ExprPtr index;
    IndexExpr(ExprPtr arr, ExprPtr idx, int l, int c)
        : Expr(l, c), array(std::move(arr)), index(std::move(idx)) {}
};

struct CallExpr : public Expr {
    std::string callee;
    std::vector<ExprPtr> args;
    CallExpr(const std::string& cName, std::vector<ExprPtr> a, int l, int c)
        : Expr(l, c), callee(cName), args(std::move(a)) {}
};

struct MemberAccessExpr : public Expr {
    ExprPtr object;
    std::string member;
    MemberAccessExpr(ExprPtr obj, const std::string& m, int l, int c)
        : Expr(l, c), object(std::move(obj)), member(m) {}
};

struct MethodCallExpr : public Expr {
    ExprPtr object;
    std::string method;
    std::vector<ExprPtr> args;
    MethodCallExpr(ExprPtr obj, const std::string& m, std::vector<ExprPtr> a, int l, int c)
        : Expr(l, c), object(std::move(obj)), method(m), args(std::move(a)) {}
};

// ============================================================================
// Statements
// ============================================================================

struct Stmt {
    int line;
    int column;
    explicit Stmt(int l = 0, int c = 0) : line(l), column(c) {}
    virtual ~Stmt() = default;
};

using StmtPtr = std::unique_ptr<Stmt>;

struct BlockStmt : public Stmt {
    std::vector<StmtPtr> statements;
    BlockStmt(std::vector<StmtPtr> stmts, int l, int c)
        : Stmt(l, c), statements(std::move(stmts)) {}
};

struct VarDeclStmt : public Stmt {
    TypeRef type;
    std::string name;
    ExprPtr initializer;           // for `int x = 5;`
    std::vector<ExprPtr> ctorArgs; // for `ClassName obj(a, b);`
    bool hasCtorCall = false;

    VarDeclStmt(TypeRef t, const std::string& n, ExprPtr init, int l, int c)
        : Stmt(l, c), type(std::move(t)), name(n), initializer(std::move(init)) {}
};

struct ArrayDeclStmt : public Stmt {
    TypeRef type;     // ARRAY
    TypeRef elemType; // element type
    std::string name;
    ExprPtr sizeExpr;              // optional
    std::vector<ExprPtr> elements; // optional initializer list
    bool hasInitList = false;

    ArrayDeclStmt(TypeRef arrT, TypeRef elemT, const std::string& n,
                  ExprPtr sz, std::vector<ExprPtr> elems, bool hasList, int l, int c)
        : Stmt(l, c), type(std::move(arrT)), elemType(std::move(elemT)), name(n),
          sizeExpr(std::move(sz)), elements(std::move(elems)), hasInitList(hasList) {}
};

struct AssignStmt : public Stmt {
    std::string name;
    ExprPtr value;
    AssignStmt(const std::string& n, ExprPtr val, int l, int c)
        : Stmt(l, c), name(n), value(std::move(val)) {}
};

struct MemberAssignStmt : public Stmt {
    ExprPtr object;
    std::string member;
    ExprPtr value;
    MemberAssignStmt(ExprPtr obj, const std::string& m, ExprPtr val, int l, int c)
        : Stmt(l, c), object(std::move(obj)), member(m), value(std::move(val)) {}
};

struct IndexAssignStmt : public Stmt {
    ExprPtr array;
    ExprPtr index;
    ExprPtr value;
    IndexAssignStmt(ExprPtr arr, ExprPtr idx, ExprPtr val, int l, int c)
        : Stmt(l, c), array(std::move(arr)), index(std::move(idx)), value(std::move(val)) {}
};

struct IfStmt : public Stmt {
    ExprPtr condition;
    StmtPtr thenBranch;
    StmtPtr elseBranch;
    IfStmt(ExprPtr cond, StmtPtr thenB, StmtPtr elseB, int l, int c)
        : Stmt(l, c), condition(std::move(cond)), thenBranch(std::move(thenB)), elseBranch(std::move(elseB)) {}
};

struct WhileStmt : public Stmt {
    ExprPtr condition;
    StmtPtr body;
    WhileStmt(ExprPtr cond, StmtPtr b, int l, int c)
        : Stmt(l, c), condition(std::move(cond)), body(std::move(b)) {}
};

struct DoWhileStmt : public Stmt {
    StmtPtr body;
    ExprPtr condition;
    DoWhileStmt(StmtPtr b, ExprPtr cond, int l, int c)
        : Stmt(l, c), body(std::move(b)), condition(std::move(cond)) {}
};

struct ForStmt : public Stmt {
    StmtPtr init;       // may be nullptr
    ExprPtr condition;  // may be nullptr (defaults to true)
    StmtPtr increment;  // may be nullptr
    StmtPtr body;
    ForStmt(StmtPtr i, ExprPtr cond, StmtPtr inc, StmtPtr b, int l, int c)
        : Stmt(l, c), init(std::move(i)), condition(std::move(cond)),
          increment(std::move(inc)), body(std::move(b)) {}
};

struct SwitchCase {
    ExprPtr test;
    std::vector<StmtPtr> stmts;
    int line = 0;
    int column = 0;
};

struct SwitchStmt : public Stmt {
    ExprPtr discriminant;
    std::vector<SwitchCase> cases;
    bool hasDefault = false;
    std::vector<StmtPtr> defaultStmts;
    int defaultLine = 0;
    int defaultColumn = 0;

    SwitchStmt(ExprPtr disc, std::vector<SwitchCase> c, bool hasDef,
               std::vector<StmtPtr> defStmts, int defL, int defC, int l, int cLine)
        : Stmt(l, cLine), discriminant(std::move(disc)), cases(std::move(c)),
          hasDefault(hasDef), defaultStmts(std::move(defStmts)),
          defaultLine(defL), defaultColumn(defC) {}
};

struct BreakStmt : public Stmt {
    BreakStmt(int l, int c) : Stmt(l, c) {}
};

struct ContinueStmt : public Stmt {
    ContinueStmt(int l, int c) : Stmt(l, c) {}
};

struct ReturnStmt : public Stmt {
    ExprPtr value; // may be nullptr for void functions
    ReturnStmt(ExprPtr val, int l, int c)
        : Stmt(l, c), value(std::move(val)) {}
};

struct PrintStmt : public Stmt {
    ExprPtr value;
    PrintStmt(ExprPtr val, int l, int c)
        : Stmt(l, c), value(std::move(val)) {}
};

struct CoutStmt : public Stmt {
    // nullptr item represents endl
    std::vector<ExprPtr> items;
    CoutStmt(std::vector<ExprPtr> it, int l, int c)
        : Stmt(l, c), items(std::move(it)) {}
};

struct CinTarget {
    std::string name;
    int line;
    int column;
};

struct CinStmt : public Stmt {
    std::vector<CinTarget> targets;
    CinStmt(std::vector<CinTarget> t, int l, int c)
        : Stmt(l, c), targets(std::move(t)) {}
};

struct ExprStmt : public Stmt {
    ExprPtr expr;
    ExprStmt(ExprPtr e, int l, int c)
        : Stmt(l, c), expr(std::move(e)) {}
};

// ============================================================================
// Functions, Classes & Program
// ============================================================================

struct Param {
    TypeRef type;
    std::string name;
    ExprPtr defaultVal;
    int line;
    int column;
};

struct FunctionDecl {
    TypeRef returnType;
    std::string name;
    std::vector<Param> params;
    std::unique_ptr<BlockStmt> body;
    bool isMethod = false;
    bool isConstructor = false;
    bool isPublic = true;
    std::string ownerClass;
    int line = 0;
    int column = 0;
};

struct FieldDecl {
    TypeRef type;
    std::string name;
    bool isPublic = false;
    int line = 0;
    int column = 0;
};

struct ClassDecl {
    std::string name;
    std::string baseClass; // empty if no inheritance
    std::vector<FieldDecl> fields;
    std::vector<std::unique_ptr<FunctionDecl>> methods;
    int line = 0;
    int column = 0;
};

struct Program {
    std::vector<std::unique_ptr<ClassDecl>> classes;
    std::vector<std::unique_ptr<FunctionDecl>> functions;
};

// ============================================================================
// AST Printer (--dump-ast)
// ============================================================================

class AstPrinter {
public:
    static void print(const Program& program, std::ostream& out = std::cout);

private:
    static void printIndent(std::ostream& out, int indent);
    static void printClass(const ClassDecl& cls, std::ostream& out, int indent);
    static void printFunction(const FunctionDecl& fn, std::ostream& out, int indent);
    static void printStmt(const Stmt* stmt, std::ostream& out, int indent);
    static void printExpr(const Expr* expr, std::ostream& out, int indent);
};

#endif // AST_H
