#ifndef LEXER_H
#define LEXER_H

#include "diagnostic.h"
#include "token.h"
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

class LexerError : public std::runtime_error {
public:
    int line;
    int column;
    int length;
    std::string code;
    std::string hint;
    LexerError(const std::string& msg, int line, int column,
               const std::string& code = "E0101", int length = 1, const std::string& hint = "")
        : std::runtime_error(msg), line(line), column(column), length(length), code(code), hint(hint) {}

    Diagnostic toDiagnostic() const {
        return Diagnostic{"error", "Lexical", code, what(), line, column, length, hint};
    }
};

struct MacroInfo {
    std::string name;
    std::string body;
    int line;
    int column;
};

struct IncludeInfo {
    std::string header;
    int line;
};

class Lexer {
public:
    explicit Lexer(const std::string& source);
    std::vector<Token> tokenize();

    const std::unordered_map<std::string, MacroInfo>& macros() const { return macros_; }
    const std::vector<IncludeInfo>& includes() const { return includes_; }

private:
    std::string source_;
    size_t pos_;
    int line_;
    int column_;
    std::unordered_map<std::string, MacroInfo> macros_;
    std::vector<IncludeInfo> includes_;

    std::vector<Token> tokenizeInternal(bool expandMacros, std::unordered_set<std::string>& activeMacros);

    bool isAtEnd() const;
    char peek(size_t offset = 0) const;
    char advance();
    void handlePreprocessor();
    void skipWhitespaceAndComments();
    Token readNumber();
    Token readString();
    Token readCharLiteral();
};

#endif // LEXER_H
