#ifndef NATIVE_CPP_H
#define NATIVE_CPP_H

#include <string>

struct NativeRunResult {
    bool compilerFound = false;
    bool compileOk = false;
    bool timedOut = false;
    int exitCode = 0;
    double compileMs = 0.0;
    double runMs = 0.0;
    std::string compilerPath;
    std::string compilerOutput;
    std::string programOutput;
    std::string asmText;
    int firstErrorLine = -1;
};

std::string findModernCppCompiler();
bool needsNativeCpp23(const std::string& source);

NativeRunResult runNativeCpp23(const std::string& source,
                               const std::string& stdinData,
                               bool compileOnly,
                               bool emitAsm,
                               bool optimize = true);

#endif // NATIVE_CPP_H
