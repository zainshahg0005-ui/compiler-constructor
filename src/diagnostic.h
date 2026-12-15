#ifndef DIAGNOSTIC_H
#define DIAGNOSTIC_H

#include <algorithm>
#include <sstream>
#include <string>
#include <vector>

struct Diagnostic {
    std::string severity = "error"; // "error" or "warning"
    std::string stage = "Compiler"; // "Lexical", "Syntax", "Semantic", "Runtime"
    std::string code = "E0000";
    std::string message;
    int line = 1;
    int column = 1;
    int length = 1;
    std::string hint;
};

inline std::string getSourceLine(const std::string& source, int line1Based) {
    if (source.empty() || line1Based < 1) return "";
    std::istringstream iss(source);
    std::string lineText;
    int cur = 0;
    while (std::getline(iss, lineText)) {
        cur++;
        if (!lineText.empty() && lineText.back() == '\r') {
            lineText.pop_back();
        }
        if (cur == line1Based) return lineText;
    }
    return "";
}

inline std::string formatCaretDiagnostic(const std::string& source, const Diagnostic& diag) {
    int ln = std::max(1, diag.line);
    int col = std::max(1, diag.column);
    std::string srcLine = getSourceLine(source, ln);
    int maxLen = std::max(1, static_cast<int>(srcLine.size()) - col + 1);
    int len = std::max(1, std::min(diag.length, maxLen));

    std::string lineStr = std::to_string(ln);
    std::string gutter = (lineStr.size() < 4)
        ? std::string(4 - lineStr.size(), ' ') + lineStr
        : lineStr;
    std::string spaces(static_cast<size_t>(col - 1), ' ');
    std::string carets = "^" + std::string(static_cast<size_t>(len - 1), '~');

    std::ostringstream oss;
    if (diag.severity == "warning") {
        oss << "warning[" << diag.code << "] on Line " << ln << ":" << col << ": " << diag.message << "\n";
    } else {
        oss << diag.stage << " Error on Line " << ln << ":" << col
            << " [" << diag.code << "]: " << diag.message << "\n";
    }
    oss << "  --> line " << ln << ":" << col << "\n";
    if (!source.empty()) {
        oss << "     |\n"
            << gutter << " | " << srcLine << "\n"
            << "     | " << spaces << carets << "\n";
    }
    if (!diag.hint.empty()) {
        oss << "     = help: " << diag.hint << "\n";
    }
    return oss.str();
}

#endif // DIAGNOSTIC_H
