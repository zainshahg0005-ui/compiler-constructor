#include "lexer.h"
#include <cctype>

Lexer::Lexer(const std::string& source)
    : source_(source), pos_(0), line_(1), column_(1) {
    if (source_.size() >= 3 &&
        static_cast<unsigned char>(source_[0]) == 0xEF &&
        static_cast<unsigned char>(source_[1]) == 0xBB &&
        static_cast<unsigned char>(source_[2]) == 0xBF) {
        pos_ = 3;
    }
}

bool Lexer::isAtEnd() const {
    return pos_ >= source_.size();
}

char Lexer::peek(size_t offset) const {
    size_t idx = pos_ + offset;
    return idx < source_.size() ? source_[idx] : '\0';
}

char Lexer::advance() {
    char c = source_[pos_++];
    if (c == '\n') {
        line_++;
        column_ = 1;
    } else {
        column_++;
    }
    return c;
}

static std::string trimStr(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

void Lexer::handlePreprocessor() {
    int startLine = line_;
    int startCol = column_;
    std::string raw;
    while (!isAtEnd() && peek() != '\n') {
        raw += advance();
    }
    std::string trimmed = trimStr(raw);
    if (trimmed.empty() || trimmed[0] != '#') return;

    size_t p = 1;
    while (p < trimmed.size() && std::isspace(static_cast<unsigned char>(trimmed[p]))) p++;
    size_t kwStart = p;
    while (p < trimmed.size() && std::isalpha(static_cast<unsigned char>(trimmed[p]))) p++;
    std::string directive = trimmed.substr(kwStart, p - kwStart);

    if (directive == "include") {
        while (p < trimmed.size() && std::isspace(static_cast<unsigned char>(trimmed[p]))) p++;
        if (p < trimmed.size() && (trimmed[p] == '<' || trimmed[p] == '"')) {
            char closeChar = (trimmed[p] == '<') ? '>' : '"';
            p++;
            size_t hStart = p;
            while (p < trimmed.size() && trimmed[p] != closeChar) p++;
            if (p < trimmed.size()) {
                includes_.push_back(IncludeInfo{trimmed.substr(hStart, p - hStart), startLine});
            }
        }
        return;
    }

    if (directive == "define") {
        while (p < trimmed.size() && std::isspace(static_cast<unsigned char>(trimmed[p]))) p++;
        if (p < trimmed.size() && (std::isalpha(static_cast<unsigned char>(trimmed[p])) || trimmed[p] == '_')) {
            size_t nStart = p;
            while (p < trimmed.size() && (std::isalnum(static_cast<unsigned char>(trimmed[p])) || trimmed[p] == '_')) p++;
            std::string macroName = trimmed.substr(nStart, p - nStart);
            std::string body = trimStr(trimmed.substr(p));
            size_t cIdx = body.find("//");
            if (cIdx != std::string::npos) {
                body = trimStr(body.substr(0, cIdx));
            }
            if (!body.empty()) {
                macros_[macroName] = MacroInfo{macroName, body, startLine, startCol};
            }
        }
    }
}

void Lexer::skipWhitespaceAndComments() {
    while (!isAtEnd()) {
        char c = peek();
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            advance();
        } else if (c == '/' && peek(1) == '/') {
            while (!isAtEnd() && peek() != '\n') advance();
        } else if (c == '/' && peek(1) == '*') {
            int startLine = line_;
            int startCol = column_;
            advance();
            advance();
            bool closed = false;
            while (!isAtEnd()) {
                if (peek() == '*' && peek(1) == '/') {
                    advance();
                    advance();
                    closed = true;
                    break;
                }
                advance();
            }
            if (!closed) {
                throw LexerError("Unterminated block comment", startLine, startCol, "E0102", 2,
                                 "Add closing '*/' before end of file");
            }
        } else if (c == '#') {
            handlePreprocessor();
        } else {
            break;
        }
    }
}

Token Lexer::readNumber() {
    int startLine = line_;
    int startCol = column_;
    std::string lexeme;
    bool isDouble = false;
    while (!isAtEnd() && std::isdigit(static_cast<unsigned char>(peek()))) {
        lexeme += advance();
    }
    if (peek() == '.' && std::isdigit(static_cast<unsigned char>(peek(1)))) {
        isDouble = true;
        lexeme += advance(); // '.'
        while (!isAtEnd() && std::isdigit(static_cast<unsigned char>(peek()))) {
            lexeme += advance();
        }
    }
    if (std::isalpha(static_cast<unsigned char>(peek())) || peek() == '_') {
        std::string bad = lexeme + peek();
        throw LexerError("Invalid numeric suffix '" + bad + "'", startLine, startCol, "E0103",
                         static_cast<int>(bad.size()));
    }
    return Token{isDouble ? TokenType::DOUBLE_LITERAL : TokenType::INT_LITERAL,
                 lexeme, startLine, startCol, ""};
}

Token Lexer::readString() {
    int startLine = line_;
    int startCol = column_;
    advance(); // opening '"'
    std::string value;
    while (!isAtEnd() && peek() != '"') {
        char c = peek();
        if (c == '\n') {
            throw LexerError("Unterminated string literal", startLine, startCol, "E0104",
                             static_cast<int>(value.size()) + 1,
                             "Close the string literal with '\"' on the same line");
        }
        if (c == '\\') {
            advance();
            if (isAtEnd()) {
                throw LexerError("Unterminated escape sequence", startLine, startCol, "E0105", 1);
            }
            char esc = advance();
            if (esc == 'n') value += '\n';
            else if (esc == 't') value += '\t';
            else if (esc == '"') value += '"';
            else if (esc == '\\') value += '\\';
            else value += esc;
        } else {
            value += advance();
        }
    }
    if (isAtEnd()) {
        throw LexerError("Unterminated string literal", startLine, startCol, "E0104",
                         static_cast<int>(value.size()) + 1,
                         "Close the string literal with '\"'");
    }
    advance(); // closing '"'
    return Token{TokenType::STRING_LITERAL, value, startLine, startCol, ""};
}

Token Lexer::readCharLiteral() {
    int startLine = line_;
    int startCol = column_;
    advance(); // opening '\''
    if (isAtEnd() || peek() == '\n') {
        throw LexerError("Unterminated char literal", startLine, startCol, "E0106", 1);
    }
    char ch = advance();
    if (ch == '\\') {
        if (isAtEnd()) {
            throw LexerError("Unterminated char literal", startLine, startCol, "E0106", 1);
        }
        char esc = advance();
        if (esc == 'n') ch = '\n';
        else if (esc == 't') ch = '\t';
        else if (esc == '\\') ch = '\\';
        else ch = esc;
    }
    if (peek() != '\'') {
        throw LexerError("Expected closing ''' for char literal", startLine, startCol, "E0106", 1);
    }
    advance(); // closing '\''
    return Token{TokenType::INT_LITERAL, std::to_string(static_cast<int>(static_cast<unsigned char>(ch))),
                 startLine, startCol, ""};
}

static TokenType keywordOrIdent(const std::string& lex) {
    static const std::unordered_map<std::string, TokenType> kw = {
        {"int",       TokenType::KW_INT},
        {"double",    TokenType::KW_DOUBLE},
        {"float",     TokenType::KW_DOUBLE},
        {"bool",      TokenType::KW_BOOL},
        {"void",      TokenType::KW_VOID},
        {"string",    TokenType::KW_STRING},
        {"true",      TokenType::KW_TRUE},
        {"false",     TokenType::KW_FALSE},
        {"if",        TokenType::KW_IF},
        {"else",      TokenType::KW_ELSE},
        {"while",     TokenType::KW_WHILE},
        {"do",        TokenType::KW_DO},
        {"for",       TokenType::KW_FOR},
        {"switch",    TokenType::KW_SWITCH},
        {"case",      TokenType::KW_CASE},
        {"default",   TokenType::KW_DEFAULT},
        {"break",     TokenType::KW_BREAK},
        {"continue",  TokenType::KW_CONTINUE},
        {"return",    TokenType::KW_RETURN},
        {"print",     TokenType::KW_PRINT},
        {"using",     TokenType::KW_USING},
        {"namespace", TokenType::KW_NAMESPACE},
        {"cout",      TokenType::KW_COUT},
        {"cin",       TokenType::KW_CIN},
        {"endl",      TokenType::KW_ENDL},
        {"class",     TokenType::KW_CLASS},
        {"public",    TokenType::KW_PUBLIC},
        {"private",   TokenType::KW_PRIVATE},
        {"this",      TokenType::KW_THIS}
    };
    auto it = kw.find(lex);
    return (it != kw.end()) ? it->second : TokenType::IDENTIFIER;
}

std::vector<Token> Lexer::tokenize() {
    std::unordered_set<std::string> activeMacros;
    return tokenizeInternal(true, activeMacros);
}

std::vector<Token> Lexer::tokenizeInternal(bool expandMacros, std::unordered_set<std::string>& activeMacros) {
    std::vector<Token> tokens;

    while (true) {
        skipWhitespaceAndComments();
        if (isAtEnd()) {
            tokens.push_back(Token{TokenType::END_OF_FILE, "<EOF>", line_, column_, ""});
            break;
        }

        int tokLine = line_;
        int tokCol = column_;
        char c = peek();

        if (std::isdigit(static_cast<unsigned char>(c))) {
            tokens.push_back(readNumber());
            continue;
        }
        if (c == '"') {
            tokens.push_back(readString());
            continue;
        }
        if (c == '\'') {
            tokens.push_back(readCharLiteral());
            continue;
        }
        if (std::isalpha(static_cast<unsigned char>(c)) || c == '_') {
            std::string lex;
            while (!isAtEnd() && (std::isalnum(static_cast<unsigned char>(peek())) || peek() == '_')) {
                lex += advance();
            }
            if (expandMacros) {
                auto mit = macros_.find(lex);
                if (mit != macros_.end() && !activeMacros.count(lex)) {
                    Lexer subLexer(mit->second.body);
                    subLexer.macros_ = macros_;
                    activeMacros.insert(lex);
                    std::vector<Token> subTokens = subLexer.tokenizeInternal(true, activeMacros);
                    activeMacros.erase(lex);
                    for (const auto& st : subTokens) {
                        if (st.type != TokenType::END_OF_FILE) {
                            tokens.push_back(Token{st.type, st.lexeme, tokLine, tokCol, lex});
                        }
                    }
                    continue;
                }
            }
            tokens.push_back(Token{keywordOrIdent(lex), lex, tokLine, tokCol, ""});
            continue;
        }

        advance();
        char next = peek();
        switch (c) {
            case '+':
                if (next == '+') { advance(); tokens.push_back(Token{TokenType::PLUS_PLUS, "++", tokLine, tokCol, ""}); }
                else if (next == '=') { advance(); tokens.push_back(Token{TokenType::PLUS_ASSIGN, "+=", tokLine, tokCol, ""}); }
                else tokens.push_back(Token{TokenType::PLUS, "+", tokLine, tokCol, ""});
                break;
            case '-':
                if (next == '-') { advance(); tokens.push_back(Token{TokenType::MINUS_MINUS, "--", tokLine, tokCol, ""}); }
                else if (next == '=') { advance(); tokens.push_back(Token{TokenType::MINUS_ASSIGN, "-=", tokLine, tokCol, ""}); }
                else if (next == '>') { advance(); tokens.push_back(Token{TokenType::ARROW, "->", tokLine, tokCol, ""}); }
                else tokens.push_back(Token{TokenType::MINUS, "-", tokLine, tokCol, ""});
                break;
            case '*':
                if (next == '=') { advance(); tokens.push_back(Token{TokenType::STAR_ASSIGN, "*=", tokLine, tokCol, ""}); }
                else tokens.push_back(Token{TokenType::STAR, "*", tokLine, tokCol, ""});
                break;
            case '/':
                if (next == '=') { advance(); tokens.push_back(Token{TokenType::SLASH_ASSIGN, "/=", tokLine, tokCol, ""}); }
                else tokens.push_back(Token{TokenType::SLASH, "/", tokLine, tokCol, ""});
                break;
            case '%':
                if (next == '=') { advance(); tokens.push_back(Token{TokenType::PERCENT_ASSIGN, "%=", tokLine, tokCol, ""}); }
                else tokens.push_back(Token{TokenType::PERCENT, "%", tokLine, tokCol, ""});
                break;
            case '=':
                if (next == '=') { advance(); tokens.push_back(Token{TokenType::EQ, "==", tokLine, tokCol, ""}); }
                else tokens.push_back(Token{TokenType::ASSIGN, "=", tokLine, tokCol, ""});
                break;
            case '!':
                if (next == '=') { advance(); tokens.push_back(Token{TokenType::NEQ, "!=", tokLine, tokCol, ""}); }
                else tokens.push_back(Token{TokenType::BANG, "!", tokLine, tokCol, ""});
                break;
            case '<':
                if (next == '<') { advance(); tokens.push_back(Token{TokenType::SHL, "<<", tokLine, tokCol, ""}); }
                else if (next == '=') { advance(); tokens.push_back(Token{TokenType::LE, "<=", tokLine, tokCol, ""}); }
                else tokens.push_back(Token{TokenType::LT, "<", tokLine, tokCol, ""});
                break;
            case '>':
                if (next == '>') { advance(); tokens.push_back(Token{TokenType::SHR, ">>", tokLine, tokCol, ""}); }
                else if (next == '=') { advance(); tokens.push_back(Token{TokenType::GE, ">=", tokLine, tokCol, ""}); }
                else tokens.push_back(Token{TokenType::GT, ">", tokLine, tokCol, ""});
                break;
            case '&':
                if (next == '&') { advance(); tokens.push_back(Token{TokenType::AND, "&&", tokLine, tokCol, ""}); }
                else throw LexerError("Unexpected '&'", tokLine, tokCol, "E0107", 1, "Use '&&' for logical AND");
                break;
            case '|':
                if (next == '|') { advance(); tokens.push_back(Token{TokenType::OR, "||", tokLine, tokCol, ""}); }
                else throw LexerError("Unexpected '|'", tokLine, tokCol, "E0108", 1, "Use '||' for logical OR");
                break;
            case '?': tokens.push_back(Token{TokenType::QUESTION, "?", tokLine, tokCol, ""}); break;
            case '.': tokens.push_back(Token{TokenType::DOT, ".", tokLine, tokCol, ""}); break;
            case ':': tokens.push_back(Token{TokenType::COLON, ":", tokLine, tokCol, ""}); break;
            case '(': tokens.push_back(Token{TokenType::LPAREN, "(", tokLine, tokCol, ""}); break;
            case ')': tokens.push_back(Token{TokenType::RPAREN, ")", tokLine, tokCol, ""}); break;
            case '{': tokens.push_back(Token{TokenType::LBRACE, "{", tokLine, tokCol, ""}); break;
            case '}': tokens.push_back(Token{TokenType::RBRACE, "}", tokLine, tokCol, ""}); break;
            case '[': tokens.push_back(Token{TokenType::LBRACKET, "[", tokLine, tokCol, ""}); break;
            case ']': tokens.push_back(Token{TokenType::RBRACKET, "]", tokLine, tokCol, ""}); break;
            case ',': tokens.push_back(Token{TokenType::COMMA, ",", tokLine, tokCol, ""}); break;
            case ';': tokens.push_back(Token{TokenType::SEMICOLON, ";", tokLine, tokCol, ""}); break;
            default:
                throw LexerError(std::string("Unexpected character '") + c + "'",
                                 tokLine, tokCol, "E0101", 1);
        }
    }

    return tokens;
}
