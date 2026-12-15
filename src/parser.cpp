#include "parser.h"
#include <algorithm>
#include <cstdlib>

Parser::Parser(const std::vector<Token>& tokens)
    : tokens_(tokens), current_(0) {}

const Token& Parser::peek(size_t offset) const {
    size_t idx = current_ + offset;
    if (idx >= tokens_.size()) return tokens_.back();
    return tokens_[idx];
}

const Token& Parser::previous() const {
    if (current_ == 0) return tokens_.front();
    return tokens_[current_ - 1];
}

bool Parser::isAtEnd() const {
    return peek().type == TokenType::END_OF_FILE;
}

bool Parser::check(TokenType type) const {
    return peek().type == type;
}

bool Parser::match(TokenType type) {
    if (check(type)) {
        advance();
        return true;
    }
    return false;
}

const Token& Parser::advance() {
    if (!isAtEnd()) current_++;
    return previous();
}

ParseError Parser::error(const Token& tok, const std::string& code,
                         const std::string& message, const std::string& hint) const {
    int len = std::max(1, static_cast<int>(tok.lexeme.size()));
    return ParseError(message, tok.line, tok.column, code, len, hint);
}

const Token& Parser::expect(TokenType type, const std::string& code,
                            const std::string& message, const std::string& hint) {
    if (check(type)) return advance();
    const Token& tok = peek();
    throw error(tok, code, message + " (got '" + tok.lexeme + "')", hint);
}

bool Parser::isBuiltinTypeToken(TokenType type) const {
    return type == TokenType::KW_INT ||
           type == TokenType::KW_DOUBLE ||
           type == TokenType::KW_BOOL ||
           type == TokenType::KW_VOID ||
           type == TokenType::KW_STRING;
}

bool Parser::isVarDeclStart() const {
    const Token& t0 = peek(0);
    const Token& t1 = peek(1);
    return (isBuiltinTypeToken(t0.type) || t0.type == TokenType::IDENTIFIER) &&
           t1.type == TokenType::IDENTIFIER;
}

TypeRef Parser::parseType() {
    const Token& tok = peek();
    if (match(TokenType::KW_INT))    return TypeRef::makeInt();
    if (match(TokenType::KW_DOUBLE)) return TypeRef::makeDouble();
    if (match(TokenType::KW_BOOL))   return TypeRef::makeBool();
    if (match(TokenType::KW_VOID))   return TypeRef::makeVoid();
    if (match(TokenType::KW_STRING)) return TypeRef::makeString();
    if (match(TokenType::IDENTIFIER)) return TypeRef::makeClass(tok.lexeme);
    throw error(tok, "E0201", "Expected type specifier, found '" + tok.lexeme + "'");
}

std::unique_ptr<Program> Parser::parse() {
    auto program = std::unique_ptr<Program>(new Program());
    while (!isAtEnd()) {
        if (match(TokenType::KW_USING)) {
            expect(TokenType::KW_NAMESPACE, "E0202", "Expected 'namespace' after 'using'");
            expect(TokenType::IDENTIFIER, "E0203", "Expected namespace name");
            expect(TokenType::SEMICOLON, "E0204", "Expected ';' after using namespace declaration", "Add ';'");
            continue;
        }
        if (check(TokenType::KW_CLASS)) {
            program->classes.push_back(parseClass());
        } else {
            program->functions.push_back(parseFunction(false, "", true));
        }
    }
    return program;
}

std::unique_ptr<ClassDecl> Parser::parseClass() {
    const Token& kw = expect(TokenType::KW_CLASS, "E0205", "Expected 'class'");
    const Token& nameTok = expect(TokenType::IDENTIFIER, "E0206", "Expected class name");

    std::string baseClass;
    if (match(TokenType::COLON)) {
        if (match(TokenType::KW_PRIVATE)) {
            throw error(previous(), "E0207", "Only public inheritance is supported");
        }
        match(TokenType::KW_PUBLIC);
        baseClass = expect(TokenType::IDENTIFIER, "E0208", "Expected base class name").lexeme;
    }

    expect(TokenType::LBRACE, "E0209", "Expected '{' before class body");

    auto cls = std::unique_ptr<ClassDecl>(new ClassDecl());
    cls->name = nameTok.lexeme;
    cls->baseClass = baseClass;
    cls->line = kw.line;
    cls->column = kw.column;

    bool currentPublic = false; // default private in C++ class
    while (!check(TokenType::RBRACE) && !isAtEnd()) {
        if (match(TokenType::KW_PUBLIC)) {
            expect(TokenType::COLON, "E0210", "Expected ':' after 'public'");
            currentPublic = true;
            continue;
        }
        if (match(TokenType::KW_PRIVATE)) {
            expect(TokenType::COLON, "E0211", "Expected ':' after 'private'");
            currentPublic = false;
            continue;
        }

        // Constructor: ClassName(...) { ... }
        if (check(TokenType::IDENTIFIER) &&
            peek(0).lexeme == cls->name &&
            peek(1).type == TokenType::LPAREN) {
            const Token& ctorTok = advance();
            expect(TokenType::LPAREN, "E0212", "Expected '('");
            std::vector<Param> params = parseParamList();
            expect(TokenType::RPAREN, "E0213", "Expected ')'");
            auto body = parseBlock();

            auto ctor = std::unique_ptr<FunctionDecl>(new FunctionDecl());
            ctor->returnType = TypeRef::makeVoid();
            ctor->name = ctorTok.lexeme;
            ctor->params = std::move(params);
            ctor->body = std::move(body);
            ctor->isMethod = true;
            ctor->isConstructor = true;
            ctor->isPublic = currentPublic;
            ctor->ownerClass = cls->name;
            ctor->line = ctorTok.line;
            ctor->column = ctorTok.column;
            cls->methods.push_back(std::move(ctor));
            continue;
        }

        const Token& startTok = peek();
        TypeRef memberType = parseType();
        const Token& memberName = expect(TokenType::IDENTIFIER, "E0214", "Expected class member name");

        if (match(TokenType::LPAREN)) {
            std::vector<Param> params = parseParamList();
            expect(TokenType::RPAREN, "E0215", "Expected ')' after method parameters");
            auto body = parseBlock();

            auto method = std::unique_ptr<FunctionDecl>(new FunctionDecl());
            method->returnType = memberType;
            method->name = memberName.lexeme;
            method->params = std::move(params);
            method->body = std::move(body);
            method->isMethod = true;
            method->isConstructor = false;
            method->isPublic = currentPublic;
            method->ownerClass = cls->name;
            method->line = memberName.line;
            method->column = memberName.column;
            cls->methods.push_back(std::move(method));
        } else {
            if (memberType.kind == DataType::VOID) {
                throw error(startTok, "E0216", "Class field cannot have type void");
            }
            expect(TokenType::SEMICOLON, "E0217", "Expected ';' after field declaration", "Add ';'");
            cls->fields.push_back(FieldDecl{
                memberType,
                memberName.lexeme,
                currentPublic,
                memberName.line,
                memberName.column
            });
        }
    }

    expect(TokenType::RBRACE, "E0218", "Expected '}' after class body");
    expect(TokenType::SEMICOLON, "E0219", "Expected ';' after class definition", "In C++, class declarations end with '};'");
    return cls;
}

std::vector<Param> Parser::parseParamList() {
    std::vector<Param> params;
    bool seenDefault = false;
    if (!check(TokenType::RPAREN)) {
        do {
            TypeRef pType = parseType();
            const Token& pName = expect(TokenType::IDENTIFIER, "E0223", "Expected parameter name");
            if (match(TokenType::LBRACKET)) {
                expect(TokenType::RBRACKET, "E0223B", "Expected ']' in array parameter");
                pType = TypeRef::makeArray(pType);
            }
            ExprPtr defaultVal;
            if (match(TokenType::ASSIGN)) {
                defaultVal = parseExpression();
                seenDefault = true;
            } else if (seenDefault) {
                throw error(pName, "E0224",
                            "Non-default parameter '" + pName.lexeme + "' cannot follow default parameter");
            }
            params.push_back(Param{pType, pName.lexeme, std::move(defaultVal), pName.line, pName.column});
        } while (match(TokenType::COMMA));
    }
    return params;
}

std::unique_ptr<FunctionDecl> Parser::parseFunction(bool isMethod, const std::string& ownerClass, bool isPublic) {
    TypeRef returnType = parseType();
    const Token& nameTok = expect(TokenType::IDENTIFIER, "E0220", "Expected function name");
    expect(TokenType::LPAREN, "E0221", "Expected '(' after function name");
    std::vector<Param> params = parseParamList();
    expect(TokenType::RPAREN, "E0222", "Expected ')' after parameter list");

    auto body = parseBlock();
    auto fn = std::unique_ptr<FunctionDecl>(new FunctionDecl());
    fn->returnType = returnType;
    fn->name = nameTok.lexeme;
    fn->params = std::move(params);
    fn->body = std::move(body);
    fn->isMethod = isMethod;
    fn->isConstructor = false;
    fn->isPublic = isPublic;
    fn->ownerClass = ownerClass;
    fn->line = nameTok.line;
    fn->column = nameTok.column;
    return fn;
}

std::unique_ptr<BlockStmt> Parser::parseBlock() {
    const Token& brace = expect(TokenType::LBRACE, "E0225", "Expected '{'");
    std::vector<StmtPtr> statements;
    while (!check(TokenType::RBRACE) && !isAtEnd()) {
        statements.push_back(parseStatement());
    }
    expect(TokenType::RBRACE, "E0226", "Expected '}'");
    return std::unique_ptr<BlockStmt>(new BlockStmt(std::move(statements), brace.line, brace.column));
}

StmtPtr Parser::parseStatement() {
    if (check(TokenType::LBRACE)) return parseBlock();
    if (check(TokenType::KW_IF)) return parseIfStatement();
    if (check(TokenType::KW_WHILE)) return parseWhileStatement();
    if (check(TokenType::KW_DO)) return parseDoWhileStatement();
    if (check(TokenType::KW_FOR)) return parseForStatement();
    if (check(TokenType::KW_SWITCH)) return parseSwitchStatement();
    if (match(TokenType::KW_BREAK)) {
        const Token& tok = previous();
        expect(TokenType::SEMICOLON, "E0227", "Expected ';' after 'break'");
        return StmtPtr(new BreakStmt(tok.line, tok.column));
    }
    if (match(TokenType::KW_CONTINUE)) {
        const Token& tok = previous();
        expect(TokenType::SEMICOLON, "E0228", "Expected ';' after 'continue'");
        return StmtPtr(new ContinueStmt(tok.line, tok.column));
    }
    if (check(TokenType::KW_RETURN)) return parseReturnStatement();
    if (check(TokenType::KW_PRINT)) return parsePrintStatement();
    if (check(TokenType::KW_COUT)) return parseCoutStatement();
    if (check(TokenType::KW_CIN)) return parseCinStatement();
    if (isVarDeclStart()) return parseVarDecl(true);
    return parseAssignOrExprStatement(true);
}

StmtPtr Parser::parseVarDecl(bool requireSemicolon) {
    TypeRef varType = parseType();
    const Token& nameTok = expect(TokenType::IDENTIFIER, "E0229", "Expected variable name");

    // Array declaration: T arr[N]; or T arr[] = { ... };
    if (match(TokenType::LBRACKET)) {
        ExprPtr sizeExpr;
        if (!check(TokenType::RBRACKET)) {
            sizeExpr = parseExpression();
        }
        expect(TokenType::RBRACKET, "E0230", "Expected ']' in array declaration");
        std::vector<ExprPtr> elements;
        bool hasList = false;
        if (match(TokenType::ASSIGN)) {
            hasList = true;
            expect(TokenType::LBRACE, "E0231", "Expected '{' for array initializer list");
            if (!check(TokenType::RBRACE)) {
                do {
                    elements.push_back(parseExpression());
                } while (match(TokenType::COMMA));
            }
            expect(TokenType::RBRACE, "E0232", "Expected '}' after array initializer list");
        }
        if (requireSemicolon) {
            expect(TokenType::SEMICOLON, "E0233", "Expected ';' after array declaration");
        }
        return StmtPtr(new ArrayDeclStmt(
            TypeRef::makeArray(varType), varType, nameTok.lexeme,
            std::move(sizeExpr), std::move(elements), hasList, nameTok.line, nameTok.column));
    }

    ExprPtr initializer;
    std::vector<ExprPtr> ctorArgs;
    bool hasCtorCall = false;

    if (match(TokenType::ASSIGN)) {
        initializer = parseExpression();
    } else if (match(TokenType::LPAREN)) {
        hasCtorCall = true;
        if (!check(TokenType::RPAREN)) {
            do {
                ctorArgs.push_back(parseExpression());
            } while (match(TokenType::COMMA));
        }
        expect(TokenType::RPAREN, "E0234", "Expected ')' after constructor arguments");
    }

    if (requireSemicolon) {
        expect(TokenType::SEMICOLON, "E0235", "Expected ';' after variable declaration",
               "Add ';' at end of statement");
    }

    auto decl = std::unique_ptr<VarDeclStmt>(
        new VarDeclStmt(varType, nameTok.lexeme, std::move(initializer), nameTok.line, nameTok.column));
    decl->ctorArgs = std::move(ctorArgs);
    decl->hasCtorCall = hasCtorCall;
    return std::move(decl);
}

StmtPtr Parser::parseIfStatement() {
    const Token& ifTok = expect(TokenType::KW_IF, "E0236", "Expected 'if'");
    expect(TokenType::LPAREN, "E0237", "Expected '(' after 'if'");
    ExprPtr condition = parseExpression();
    expect(TokenType::RPAREN, "E0238", "Expected ')' after if condition");
    StmtPtr thenBranch = parseStatement();
    StmtPtr elseBranch;
    if (match(TokenType::KW_ELSE)) {
        elseBranch = parseStatement();
    }
    return StmtPtr(new IfStmt(std::move(condition), std::move(thenBranch), std::move(elseBranch),
                              ifTok.line, ifTok.column));
}

StmtPtr Parser::parseWhileStatement() {
    const Token& whileTok = expect(TokenType::KW_WHILE, "E0239", "Expected 'while'");
    expect(TokenType::LPAREN, "E0240", "Expected '(' after 'while'");
    ExprPtr condition = parseExpression();
    expect(TokenType::RPAREN, "E0241", "Expected ')' after while condition");
    StmtPtr body = parseStatement();
    return StmtPtr(new WhileStmt(std::move(condition), std::move(body), whileTok.line, whileTok.column));
}

StmtPtr Parser::parseDoWhileStatement() {
    const Token& doTok = expect(TokenType::KW_DO, "E0242", "Expected 'do'");
    StmtPtr body = parseStatement();
    expect(TokenType::KW_WHILE, "E0243", "Expected 'while' after do-block");
    expect(TokenType::LPAREN, "E0244", "Expected '(' after 'while'");
    ExprPtr condition = parseExpression();
    expect(TokenType::RPAREN, "E0245", "Expected ')' after do-while condition");
    expect(TokenType::SEMICOLON, "E0246", "Expected ';' after do-while statement");
    return StmtPtr(new DoWhileStmt(std::move(body), std::move(condition), doTok.line, doTok.column));
}

StmtPtr Parser::parseForStatement() {
    const Token& forTok = expect(TokenType::KW_FOR, "E0247", "Expected 'for'");
    expect(TokenType::LPAREN, "E0248", "Expected '(' after 'for'");

    StmtPtr init;
    if (!check(TokenType::SEMICOLON)) {
        init = isVarDeclStart() ? parseVarDecl(true) : parseAssignOrExprStatement(true);
    } else {
        expect(TokenType::SEMICOLON, "E0249", "Expected ';'");
    }

    ExprPtr condition;
    if (!check(TokenType::SEMICOLON)) {
        condition = parseExpression();
    }
    expect(TokenType::SEMICOLON, "E0250", "Expected ';' after for condition");

    StmtPtr increment;
    if (!check(TokenType::RPAREN)) {
        increment = parseAssignOrExprStatement(false);
    }
    expect(TokenType::RPAREN, "E0251", "Expected ')' after for clauses");

    StmtPtr body = parseStatement();
    return StmtPtr(new ForStmt(std::move(init), std::move(condition), std::move(increment),
                               std::move(body), forTok.line, forTok.column));
}

StmtPtr Parser::parseSwitchStatement() {
    const Token& swTok = expect(TokenType::KW_SWITCH, "E0252", "Expected 'switch'");
    expect(TokenType::LPAREN, "E0253", "Expected '(' after 'switch'");
    ExprPtr discriminant = parseExpression();
    expect(TokenType::RPAREN, "E0254", "Expected ')' after switch expression");
    expect(TokenType::LBRACE, "E0255", "Expected '{' before switch cases");

    std::vector<SwitchCase> cases;
    bool hasDefault = false;
    std::vector<StmtPtr> defaultStmts;
    int defaultLine = 0;
    int defaultCol = 0;

    while (!check(TokenType::RBRACE) && !isAtEnd()) {
        if (match(TokenType::KW_CASE)) {
            const Token& cTok = previous();
            ExprPtr test = parseExpression();
            expect(TokenType::COLON, "E0256", "Expected ':' after case value");
            std::vector<StmtPtr> stmts;
            while (!check(TokenType::KW_CASE) && !check(TokenType::KW_DEFAULT) &&
                   !check(TokenType::RBRACE) && !isAtEnd()) {
                stmts.push_back(parseStatement());
            }
            cases.push_back(SwitchCase{std::move(test), std::move(stmts), cTok.line, cTok.column});
        } else if (match(TokenType::KW_DEFAULT)) {
            const Token& dTok = previous();
            expect(TokenType::COLON, "E0257", "Expected ':' after 'default'");
            hasDefault = true;
            defaultLine = dTok.line;
            defaultCol = dTok.column;
            defaultStmts.clear();
            while (!check(TokenType::KW_CASE) && !check(TokenType::KW_DEFAULT) &&
                   !check(TokenType::RBRACE) && !isAtEnd()) {
                defaultStmts.push_back(parseStatement());
            }
        } else {
            const Token& bad = peek();
            throw error(bad, "E0258", "Expected 'case' or 'default' inside switch, got '" + bad.lexeme + "'");
        }
    }

    expect(TokenType::RBRACE, "E0259", "Expected '}' after switch body");
    return StmtPtr(new SwitchStmt(std::move(discriminant), std::move(cases), hasDefault,
                                  std::move(defaultStmts), defaultLine, defaultCol,
                                  swTok.line, swTok.column));
}

StmtPtr Parser::parseReturnStatement() {
    const Token& retTok = expect(TokenType::KW_RETURN, "E0260", "Expected 'return'");
    ExprPtr value;
    if (!check(TokenType::SEMICOLON)) {
        value = parseExpression();
    }
    expect(TokenType::SEMICOLON, "E0261", "Expected ';' after return statement");
    return StmtPtr(new ReturnStmt(std::move(value), retTok.line, retTok.column));
}

StmtPtr Parser::parsePrintStatement() {
    const Token& printTok = expect(TokenType::KW_PRINT, "E0262", "Expected 'print'");
    expect(TokenType::LPAREN, "E0263", "Expected '(' after 'print'");
    ExprPtr value = parseExpression();
    expect(TokenType::RPAREN, "E0264", "Expected ')' after print expression");
    expect(TokenType::SEMICOLON, "E0265", "Expected ';' after print statement");
    return StmtPtr(new PrintStmt(std::move(value), printTok.line, printTok.column));
}

StmtPtr Parser::parseCoutStatement() {
    const Token& coutTok = expect(TokenType::KW_COUT, "E0266", "Expected 'cout'");
    std::vector<ExprPtr> items;
    expect(TokenType::SHL, "E0267", "Expected '<<' after 'cout'");
    do {
        if (match(TokenType::KW_ENDL)) {
            items.push_back(nullptr);
        } else {
            items.push_back(parseExpression());
        }
    } while (match(TokenType::SHL));
    expect(TokenType::SEMICOLON, "E0268", "Expected ';' after cout statement");
    return StmtPtr(new CoutStmt(std::move(items), coutTok.line, coutTok.column));
}

StmtPtr Parser::parseCinStatement() {
    const Token& cinTok = expect(TokenType::KW_CIN, "E0269", "Expected 'cin'");
    std::vector<CinTarget> targets;
    expect(TokenType::SHR, "E0270", "Expected '>>' after 'cin'");
    do {
        const Token& idTok = expect(TokenType::IDENTIFIER, "E0271", "Expected variable name after '>>'");
        targets.push_back(CinTarget{idTok.lexeme, idTok.line, idTok.column});
    } while (match(TokenType::SHR));
    expect(TokenType::SEMICOLON, "E0272", "Expected ';' after cin statement");
    return StmtPtr(new CinStmt(std::move(targets), cinTok.line, cinTok.column));
}

static ExprPtr cloneSimpleLValue(const Expr* expr) {
    if (const auto* v = dynamic_cast<const VarExpr*>(expr)) {
        return ExprPtr(new VarExpr(v->name, v->line, v->column));
    }
    if (const auto* t = dynamic_cast<const ThisExpr*>(expr)) {
        return ExprPtr(new ThisExpr(t->line, t->column));
    }
    if (const auto* m = dynamic_cast<const MemberAccessExpr*>(expr)) {
        return ExprPtr(new MemberAccessExpr(cloneSimpleLValue(m->object.get()), m->member, m->line, m->column));
    }
    return nullptr;
}

StmtPtr Parser::parseAssignOrExprStatement(bool requireSemicolon) {
    ExprPtr expr = parseExpression();

    std::string compoundOp;
    bool isAssign = false;
    Token opTok = peek();

    if (match(TokenType::ASSIGN)) { isAssign = true; }
    else if (match(TokenType::PLUS_ASSIGN)) { isAssign = true; compoundOp = "+"; }
    else if (match(TokenType::MINUS_ASSIGN)) { isAssign = true; compoundOp = "-"; }
    else if (match(TokenType::STAR_ASSIGN)) { isAssign = true; compoundOp = "*"; }
    else if (match(TokenType::SLASH_ASSIGN)) { isAssign = true; compoundOp = "/"; }
    else if (match(TokenType::PERCENT_ASSIGN)) { isAssign = true; compoundOp = "%"; }

    if (isAssign) {
        ExprPtr rhs = parseExpression();
        if (requireSemicolon) {
            expect(TokenType::SEMICOLON, "E0273", "Expected ';' after assignment", "Add ';' at end of line");
        }

        if (auto* var = dynamic_cast<VarExpr*>(expr.get())) {
            if (!compoundOp.empty()) {
                rhs = ExprPtr(new BinaryExpr(
                    compoundOp,
                    ExprPtr(new VarExpr(var->name, var->line, var->column)),
                    std::move(rhs),
                    opTok.line, opTok.column));
            }
            return StmtPtr(new AssignStmt(var->name, std::move(rhs), var->line, var->column));
        }

        if (auto* mem = dynamic_cast<MemberAccessExpr*>(expr.get())) {
            if (!compoundOp.empty()) {
                ExprPtr clonedObj = cloneSimpleLValue(mem->object.get());
                if (!clonedObj) {
                    throw error(opTok, "E0274", "Complex object expression not supported with compound assignment");
                }
                ExprPtr lhsCopy(new MemberAccessExpr(std::move(clonedObj), mem->member, mem->line, mem->column));
                rhs = ExprPtr(new BinaryExpr(compoundOp, std::move(lhsCopy), std::move(rhs), opTok.line, opTok.column));
            }
            return StmtPtr(new MemberAssignStmt(std::move(mem->object), mem->member, std::move(rhs),
                                                mem->line, mem->column));
        }

        if (auto* idx = dynamic_cast<IndexExpr*>(expr.get())) {
            if (!compoundOp.empty()) {
                ExprPtr arrClone = cloneSimpleLValue(idx->array.get());
                if (!arrClone) {
                    throw error(opTok, "E0274", "Complex array expression not supported with compound assignment");
                }
                // For compound assignment on index, clone simple index if VarExpr/IntLiteral
                ExprPtr idxClone;
                if (auto* iv = dynamic_cast<VarExpr*>(idx->index.get())) {
                    idxClone = ExprPtr(new VarExpr(iv->name, iv->line, iv->column));
                } else if (auto* il = dynamic_cast<IntLiteralExpr*>(idx->index.get())) {
                    idxClone = ExprPtr(new IntLiteralExpr(il->value, il->line, il->column));
                } else {
                    throw error(opTok, "E0274", "Complex index expression not supported with compound assignment");
                }
                ExprPtr lhsCopy(new IndexExpr(std::move(arrClone), std::move(idxClone), idx->line, idx->column));
                rhs = ExprPtr(new BinaryExpr(compoundOp, std::move(lhsCopy), std::move(rhs), opTok.line, opTok.column));
            }
            return StmtPtr(new IndexAssignStmt(std::move(idx->array), std::move(idx->index), std::move(rhs),
                                               idx->line, idx->column));
        }

        throw error(opTok, "E0274", "Invalid assignment target");
    }

    if (requireSemicolon) {
        expect(TokenType::SEMICOLON, "E0275", "Expected ';' after expression statement", "Check for missing ';'");
    }
    int el = expr->line;
    int ec = expr->column;
    return StmtPtr(new ExprStmt(std::move(expr), el, ec));
}

ExprPtr Parser::parseExpression() {
    return parseTernary();
}

ExprPtr Parser::parseTernary() {
    ExprPtr cond = parseLogicalOr();
    if (match(TokenType::QUESTION)) {
        const Token& qTok = previous();
        ExprPtr thenExpr = parseExpression();
        expect(TokenType::COLON, "E0276", "Expected ':' in ternary '? :' expression");
        ExprPtr elseExpr = parseTernary();
        return ExprPtr(new TernaryExpr(std::move(cond), std::move(thenExpr), std::move(elseExpr),
                                       qTok.line, qTok.column));
    }
    return cond;
}

ExprPtr Parser::parseLogicalOr() {
    ExprPtr left = parseLogicalAnd();
    while (match(TokenType::OR)) {
        const Token& op = previous();
        ExprPtr right = parseLogicalAnd();
        left = ExprPtr(new BinaryExpr("||", std::move(left), std::move(right), op.line, op.column));
    }
    return left;
}

ExprPtr Parser::parseLogicalAnd() {
    ExprPtr left = parseEquality();
    while (match(TokenType::AND)) {
        const Token& op = previous();
        ExprPtr right = parseEquality();
        left = ExprPtr(new BinaryExpr("&&", std::move(left), std::move(right), op.line, op.column));
    }
    return left;
}

ExprPtr Parser::parseEquality() {
    ExprPtr left = parseComparison();
    while (match(TokenType::EQ) || match(TokenType::NEQ)) {
        const Token& op = previous();
        ExprPtr right = parseComparison();
        left = ExprPtr(new BinaryExpr(op.lexeme, std::move(left), std::move(right), op.line, op.column));
    }
    return left;
}

ExprPtr Parser::parseComparison() {
    ExprPtr left = parseTerm();
    while (match(TokenType::LT) || match(TokenType::GT) ||
           match(TokenType::LE) || match(TokenType::GE)) {
        const Token& op = previous();
        ExprPtr right = parseTerm();
        left = ExprPtr(new BinaryExpr(op.lexeme, std::move(left), std::move(right), op.line, op.column));
    }
    return left;
}

ExprPtr Parser::parseTerm() {
    ExprPtr left = parseFactor();
    while (match(TokenType::PLUS) || match(TokenType::MINUS)) {
        const Token& op = previous();
        ExprPtr right = parseFactor();
        left = ExprPtr(new BinaryExpr(op.lexeme, std::move(left), std::move(right), op.line, op.column));
    }
    return left;
}

ExprPtr Parser::parseFactor() {
    ExprPtr left = parseUnary();
    while (match(TokenType::STAR) || match(TokenType::SLASH) || match(TokenType::PERCENT)) {
        const Token& op = previous();
        ExprPtr right = parseUnary();
        left = ExprPtr(new BinaryExpr(op.lexeme, std::move(left), std::move(right), op.line, op.column));
    }
    return left;
}

ExprPtr Parser::parseUnary() {
    if (match(TokenType::MINUS) || match(TokenType::BANG)) {
        const Token& op = previous();
        ExprPtr operand = parseUnary();
        return ExprPtr(new UnaryExpr(op.lexeme, std::move(operand), op.line, op.column));
    }
    if (match(TokenType::PLUS_PLUS) || match(TokenType::MINUS_MINUS)) {
        const Token& op = previous();
        ExprPtr target = parseUnary();
        return ExprPtr(new UpdateExpr(op.lexeme, std::move(target), true, op.line, op.column));
    }
    return parsePostfix();
}

ExprPtr Parser::parsePostfix() {
    ExprPtr expr = parsePrimary();

    while (true) {
        if (match(TokenType::DOT) || match(TokenType::ARROW)) {
            const Token& opTok = previous();
            const Token& memberTok = expect(TokenType::IDENTIFIER, "E0277", "Expected member name");
            if (match(TokenType::LPAREN)) {
                std::vector<ExprPtr> args;
                if (!check(TokenType::RPAREN)) {
                    do {
                        args.push_back(parseExpression());
                    } while (match(TokenType::COMMA));
                }
                expect(TokenType::RPAREN, "E0278", "Expected ')' after method arguments");
                expr = ExprPtr(new MethodCallExpr(
                    std::move(expr), memberTok.lexeme, std::move(args), opTok.line, opTok.column));
            } else {
                expr = ExprPtr(new MemberAccessExpr(
                    std::move(expr), memberTok.lexeme, opTok.line, opTok.column));
            }
        } else if (match(TokenType::LBRACKET)) {
            const Token& brTok = previous();
            ExprPtr index = parseExpression();
            expect(TokenType::RBRACKET, "E0279", "Expected ']' after array index");
            expr = ExprPtr(new IndexExpr(std::move(expr), std::move(index), brTok.line, brTok.column));
        } else if (match(TokenType::PLUS_PLUS) || match(TokenType::MINUS_MINUS)) {
            const Token& opTok = previous();
            expr = ExprPtr(new UpdateExpr(opTok.lexeme, std::move(expr), false, opTok.line, opTok.column));
        } else {
            break;
        }
    }

    return expr;
}

ExprPtr Parser::parsePrimary() {
    const Token& tok = peek();
    if (match(TokenType::INT_LITERAL)) {
        return ExprPtr(new IntLiteralExpr(std::stoi(tok.lexeme), tok.line, tok.column));
    }
    if (match(TokenType::DOUBLE_LITERAL)) {
        return ExprPtr(new DoubleLiteralExpr(std::strtod(tok.lexeme.c_str(), nullptr), tok.line, tok.column));
    }
    if (match(TokenType::KW_TRUE)) {
        return ExprPtr(new BoolLiteralExpr(true, tok.line, tok.column));
    }
    if (match(TokenType::KW_FALSE)) {
        return ExprPtr(new BoolLiteralExpr(false, tok.line, tok.column));
    }
    if (match(TokenType::STRING_LITERAL)) {
        return ExprPtr(new StringLiteralExpr(tok.lexeme, tok.line, tok.column));
    }
    if (match(TokenType::KW_THIS)) {
        return ExprPtr(new ThisExpr(tok.line, tok.column));
    }
    if (match(TokenType::IDENTIFIER)) {
        if (match(TokenType::LPAREN)) {
            std::vector<ExprPtr> args;
            if (!check(TokenType::RPAREN)) {
                do {
                    args.push_back(parseExpression());
                } while (match(TokenType::COMMA));
            }
            expect(TokenType::RPAREN, "E0280", "Expected ')' after function arguments");
            return ExprPtr(new CallExpr(tok.lexeme, std::move(args), tok.line, tok.column));
        }
        return ExprPtr(new VarExpr(tok.lexeme, tok.line, tok.column));
    }
    if (match(TokenType::LPAREN)) {
        ExprPtr inner = parseExpression();
        expect(TokenType::RPAREN, "E0281", "Expected ')' after grouped expression");
        return inner;
    }

    throw error(tok, "E0200", "Unexpected token '" + tok.lexeme + "'");
}
