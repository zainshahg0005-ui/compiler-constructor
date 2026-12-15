#ifndef TOKEN_H
#define TOKEN_H

#include <string>

enum class TokenType {
    // Keywords
    KW_INT,
    KW_DOUBLE,
    KW_BOOL,
    KW_VOID,
    KW_STRING,
    KW_TRUE,
    KW_FALSE,
    KW_IF,
    KW_ELSE,
    KW_WHILE,
    KW_DO,
    KW_FOR,
    KW_SWITCH,
    KW_CASE,
    KW_DEFAULT,
    KW_BREAK,
    KW_CONTINUE,
    KW_RETURN,
    KW_PRINT,
    KW_USING,
    KW_NAMESPACE,
    KW_COUT,
    KW_CIN,
    KW_ENDL,
    KW_CLASS,
    KW_PUBLIC,
    KW_PRIVATE,
    KW_THIS,

    // Identifiers and Literals
    IDENTIFIER,
    INT_LITERAL,
    DOUBLE_LITERAL,
    STRING_LITERAL,

    // Arithmetic & Assignment
    PLUS,
    MINUS,
    STAR,
    SLASH,
    PERCENT,
    ASSIGN,
    PLUS_ASSIGN,    // +=
    MINUS_ASSIGN,   // -=
    STAR_ASSIGN,    // *=
    SLASH_ASSIGN,   // /=
    PERCENT_ASSIGN, // %=
    PLUS_PLUS,      // ++
    MINUS_MINUS,    // --

    // Comparison & Logical
    EQ,             // ==
    NEQ,            // !=
    LT,             // <
    GT,             // >
    LE,             // <=
    GE,             // >=
    SHL,            // <<
    SHR,            // >>
    AND,            // &&
    OR,             // ||
    BANG,           // !
    QUESTION,       // ?

    // Member Access & Punctuation
    DOT,            // .
    ARROW,          // ->
    COLON,          // :
    LPAREN,         // (
    RPAREN,         // )
    LBRACE,         // {
    RBRACE,         // }
    LBRACKET,       // [
    RBRACKET,       // ]
    COMMA,          // ,
    SEMICOLON,      // ;

    // End of file
    END_OF_FILE
};

struct Token {
    TokenType type;
    std::string lexeme;
    int line;
    int column;
    std::string fromMacro;
};

inline std::string tokenTypeToString(TokenType type) {
    switch (type) {
        case TokenType::KW_INT:         return "KW_INT";
        case TokenType::KW_DOUBLE:      return "KW_DOUBLE";
        case TokenType::KW_BOOL:        return "KW_BOOL";
        case TokenType::KW_VOID:        return "KW_VOID";
        case TokenType::KW_STRING:      return "KW_STRING";
        case TokenType::KW_TRUE:        return "KW_TRUE";
        case TokenType::KW_FALSE:       return "KW_FALSE";
        case TokenType::KW_IF:          return "KW_IF";
        case TokenType::KW_ELSE:        return "KW_ELSE";
        case TokenType::KW_WHILE:       return "KW_WHILE";
        case TokenType::KW_DO:          return "KW_DO";
        case TokenType::KW_FOR:         return "KW_FOR";
        case TokenType::KW_SWITCH:      return "KW_SWITCH";
        case TokenType::KW_CASE:        return "KW_CASE";
        case TokenType::KW_DEFAULT:     return "KW_DEFAULT";
        case TokenType::KW_BREAK:       return "KW_BREAK";
        case TokenType::KW_CONTINUE:    return "KW_CONTINUE";
        case TokenType::KW_RETURN:      return "KW_RETURN";
        case TokenType::KW_PRINT:       return "KW_PRINT";
        case TokenType::KW_USING:       return "KW_USING";
        case TokenType::KW_NAMESPACE:   return "KW_NAMESPACE";
        case TokenType::KW_COUT:        return "KW_COUT";
        case TokenType::KW_CIN:         return "KW_CIN";
        case TokenType::KW_ENDL:        return "KW_ENDL";
        case TokenType::KW_CLASS:       return "KW_CLASS";
        case TokenType::KW_PUBLIC:      return "KW_PUBLIC";
        case TokenType::KW_PRIVATE:     return "KW_PRIVATE";
        case TokenType::KW_THIS:        return "KW_THIS";
        case TokenType::IDENTIFIER:     return "IDENTIFIER";
        case TokenType::INT_LITERAL:    return "INT_LITERAL";
        case TokenType::DOUBLE_LITERAL: return "DOUBLE_LITERAL";
        case TokenType::STRING_LITERAL: return "STRING_LITERAL";
        case TokenType::PLUS:           return "PLUS";
        case TokenType::MINUS:          return "MINUS";
        case TokenType::STAR:           return "STAR";
        case TokenType::SLASH:          return "SLASH";
        case TokenType::PERCENT:        return "PERCENT";
        case TokenType::ASSIGN:         return "ASSIGN";
        case TokenType::PLUS_ASSIGN:    return "PLUS_ASSIGN";
        case TokenType::MINUS_ASSIGN:   return "MINUS_ASSIGN";
        case TokenType::STAR_ASSIGN:    return "STAR_ASSIGN";
        case TokenType::SLASH_ASSIGN:   return "SLASH_ASSIGN";
        case TokenType::PERCENT_ASSIGN: return "PERCENT_ASSIGN";
        case TokenType::PLUS_PLUS:      return "PLUS_PLUS";
        case TokenType::MINUS_MINUS:    return "MINUS_MINUS";
        case TokenType::EQ:             return "EQ";
        case TokenType::NEQ:            return "NEQ";
        case TokenType::LT:             return "LT";
        case TokenType::GT:             return "GT";
        case TokenType::LE:             return "LE";
        case TokenType::GE:             return "GE";
        case TokenType::SHL:            return "SHL";
        case TokenType::SHR:            return "SHR";
        case TokenType::AND:            return "AND";
        case TokenType::OR:             return "OR";
        case TokenType::BANG:           return "BANG";
        case TokenType::QUESTION:       return "QUESTION";
        case TokenType::DOT:            return "DOT";
        case TokenType::ARROW:          return "ARROW";
        case TokenType::COLON:          return "COLON";
        case TokenType::LPAREN:         return "LPAREN";
        case TokenType::RPAREN:         return "RPAREN";
        case TokenType::LBRACE:         return "LBRACE";
        case TokenType::RBRACE:         return "RBRACE";
        case TokenType::LBRACKET:       return "LBRACKET";
        case TokenType::RBRACKET:       return "RBRACKET";
        case TokenType::COMMA:          return "COMMA";
        case TokenType::SEMICOLON:      return "SEMICOLON";
        case TokenType::END_OF_FILE:    return "EOF";
    }
    return "UNKNOWN";
}

#endif // TOKEN_H
