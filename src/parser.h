#ifndef PARSER_H
#define PARSER_H

#include "ast.h"
#include "diagnostic.h"
#include "token.h"
#include <stdexcept>
#include <vector>

class ParseError : public std::runtime_error {
public:
    int line;
    int column;
    int length;
    std::string code;
    std::string hint;
    ParseError(const std::string& msg, int line, int column,
               const std::string& code = "E0200", int length = 1, const std::string& hint = "")
        : std::runtime_error(msg), line(line), column(column), length(length), code(code), hint(hint) {}

    Diagnostic toDiagnostic() const {
        return Diagnostic{"error", "Syntax", code, what(), line, column, length, hint};
    }
};

class Parser {
public:
    explicit Parser(const std::vector<Token>& tokens);
    std::unique_ptr<Program> parse();

private:
    const std::vector<Token>& tokens_;
    size_t current_;

    const Token& peek(size_t offset = 0) const;
    const Token& previous() const;
    bool isAtEnd() const;
    bool check(TokenType type) const;
    bool match(TokenType type);
    const Token& advance();
    const Token& expect(TokenType type, const std::string& code,
                        const std::string& message, const std::string& hint = "");
    ParseError error(const Token& tok, const std::string& code,
                     const std::string& message, const std::string& hint = "") const;

    bool isBuiltinTypeToken(TokenType type) const;
    bool isVarDeclStart() const;
    TypeRef parseType();

    std::unique_ptr<ClassDecl> parseClass();
    std::unique_ptr<FunctionDecl> parseFunction(bool isMethod = false,
                                                const std::string& ownerClass = "",
                                                bool isPublic = true);
    std::vector<Param> parseParamList();
    std::unique_ptr<BlockStmt> parseBlock();
    StmtPtr parseStatement();
    StmtPtr parseVarDecl(bool requireSemicolon = true);
    StmtPtr parseIfStatement();
    StmtPtr parseWhileStatement();
    StmtPtr parseDoWhileStatement();
    StmtPtr parseForStatement();
    StmtPtr parseSwitchStatement();
    StmtPtr parseReturnStatement();
    StmtPtr parsePrintStatement();
    StmtPtr parseCoutStatement();
    StmtPtr parseCinStatement();
    StmtPtr parseAssignOrExprStatement(bool requireSemicolon = true);

    ExprPtr parseExpression();
    ExprPtr parseTernary();
    ExprPtr parseLogicalOr();
    ExprPtr parseLogicalAnd();
    ExprPtr parseEquality();
    ExprPtr parseComparison();
    ExprPtr parseTerm();
    ExprPtr parseFactor();
    ExprPtr parseUnary();
    ExprPtr parsePostfix();
    ExprPtr parsePrimary();
};

#endif // PARSER_H
