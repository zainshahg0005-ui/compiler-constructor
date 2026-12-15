#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "native_cpp.h"

#include <atomic>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <vector>

static bool fileExistsWin(const std::string& path) {
    DWORD attr = GetFileAttributesA(path.c_str());
    return attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY);
}

static std::string runHiddenProcess(const std::string& cmdLine,
                                    const std::string& stdinFile,
                                    DWORD& outExitCode,
                                    DWORD timeoutMs = 15000,
                                    bool* outTimedOut = nullptr) {
    if (outTimedOut) *outTimedOut = false;
    SECURITY_ATTRIBUTES sa = {};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;

    HANDLE readPipe = nullptr;
    HANDLE writePipe = nullptr;
    if (!CreatePipe(&readPipe, &writePipe, &sa, 0)) {
        outExitCode = 1;
        return "Error: Failed to create output pipe.\n";
    }
    SetHandleInformation(readPipe, HANDLE_FLAG_INHERIT, 0);

    HANDLE inHandle = INVALID_HANDLE_VALUE;
    if (!stdinFile.empty()) {
        inHandle = CreateFileA(stdinFile.c_str(), GENERIC_READ, FILE_SHARE_READ,
                               &sa, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    } else {
        inHandle = CreateFileA("NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                               &sa, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    }

    STARTUPINFOA si = {};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.hStdOutput = writePipe;
    si.hStdError = writePipe;
    si.hStdInput = (inHandle != INVALID_HANDLE_VALUE)
        ? inHandle
        : GetStdHandle(STD_INPUT_HANDLE);
    si.wShowWindow = SW_HIDE;

    PROCESS_INFORMATION pi = {};
    std::vector<char> cmdBuf(cmdLine.begin(), cmdLine.end());
    cmdBuf.push_back('\0');

    BOOL ok = CreateProcessA(
        nullptr, cmdBuf.data(), nullptr, nullptr, TRUE,
        CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi
    );
    CloseHandle(writePipe);
    if (inHandle != INVALID_HANDLE_VALUE) CloseHandle(inHandle);

    if (!ok) {
        CloseHandle(readPipe);
        outExitCode = 1;
        return "Error: Failed to launch process: " + cmdLine + "\n";
    }

    std::string captured;
    char buf[4096];
    auto drainPipe = [&]() {
        DWORD avail = 0;
        while (PeekNamedPipe(readPipe, nullptr, 0, nullptr, &avail, nullptr) && avail > 0) {
            DWORD toRead = avail < (sizeof(buf) - 1) ? avail : static_cast<DWORD>(sizeof(buf) - 1);
            DWORD bytesRead = 0;
            if (!ReadFile(readPipe, buf, toRead, &bytesRead, nullptr) || bytesRead == 0) break;
            buf[bytesRead] = '\0';
            captured += buf;
        }
    };

    auto startTick = std::chrono::steady_clock::now();
    while (true) {
        drainPipe();
        DWORD waitRes = WaitForSingleObject(pi.hProcess, 25);
        if (waitRes == WAIT_OBJECT_0) break;
        auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - startTick).count();
        if (elapsed >= static_cast<long long>(timeoutMs)) {
            if (outTimedOut) *outTimedOut = true;
            TerminateProcess(pi.hProcess, 124);
            WaitForSingleObject(pi.hProcess, 1000);
            break;
        }
    }
    drainPipe();
    CloseHandle(readPipe);

    GetExitCodeProcess(pi.hProcess, &outExitCode);
    if (outTimedOut && *outTimedOut) outExitCode = 124;
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    std::string clean;
    clean.reserve(captured.size());
    for (char c : captured) if (c != '\r') clean += c;
    return clean;
}

static int queryGccMajorVersion(const std::string& exePath) {
    DWORD code = 1;
    std::string out = runHiddenProcess("\"" + exePath + "\" -dumpversion", "", code);
    if (code != 0 || out.empty()) return 0;
    return std::atoi(out.c_str());
}

static std::string findWinLibsInDir(const std::string& baseDir) {
    WIN32_FIND_DATAA fd = {};
    std::string pattern = baseDir + "\\BrechtSanders.WinLibs*";
    HANDLE h = FindFirstFileA(pattern.c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return "";
    std::string found;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            std::string cand1 = baseDir + "\\" + fd.cFileName + "\\mingw64\\bin\\g++.exe";
            if (fileExistsWin(cand1)) { found = cand1; break; }
            std::string cand2 = baseDir + "\\" + fd.cFileName + "\\mingw32\\bin\\g++.exe";
            if (fileExistsWin(cand2)) { found = cand2; break; }
        }
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    return found;
}

std::string findModernCppCompiler() {
    const char* preferred[] = {
        "C:\\Users\\Public\\WinLibs64\\bin\\g++.exe",
        "C:\\WinLibs64\\bin\\g++.exe",
        "C:\\msys64\\ucrt64\\bin\\g++.exe",
        "C:\\msys64\\mingw64\\bin\\g++.exe",
        "C:\\Program Files\\LLVM\\bin\\clang++.exe",
        "C:\\mingw64\\bin\\g++.exe"
    };
    for (const char* c : preferred) {
        if (fileExistsWin(c) && queryGccMajorVersion(c) >= 11) return c;
    }

    char localApp[MAX_PATH] = {0};
    if (GetEnvironmentVariableA("LOCALAPPDATA", localApp, MAX_PATH) > 0) {
        std::string la(localApp);
        std::string linkGpp = la + "\\Microsoft\\WinGet\\Links\\g++.exe";
        if (fileExistsWin(linkGpp) && queryGccMajorVersion(linkGpp) >= 11) return linkGpp;

        std::string pkgGpp = findWinLibsInDir(la + "\\Microsoft\\WinGet\\Packages");
        if (!pkgGpp.empty() && queryGccMajorVersion(pkgGpp) >= 11) return pkgGpp;
    }

    char pathBuf[MAX_PATH] = {0};
    if (SearchPathA(nullptr, "g++.exe", nullptr, MAX_PATH, pathBuf, nullptr) > 0) {
        if (queryGccMajorVersion(pathBuf) >= 11) return pathBuf;
    }
    if (SearchPathA(nullptr, "clang++.exe", nullptr, MAX_PATH, pathBuf, nullptr) > 0) {
        if (queryGccMajorVersion(pathBuf) >= 11) return pathBuf;
    }
    return "";
}

static std::string stripCommentsAndStringsForDetect(const std::string& src) {
    std::string out;
    out.reserve(src.size());
    const size_t n = src.size();
    size_t i = 0;
    while (i < n) {
        char c = src[i];
        if (c == '/' && i + 1 < n && src[i + 1] == '/') {
            while (i < n && src[i] != '\n') ++i;
            continue;
        }
        if (c == '/' && i + 1 < n && src[i + 1] == '*') {
            i += 2;
            while (i + 1 < n && !(src[i] == '*' && src[i + 1] == '/')) ++i;
            if (i + 1 < n) i += 2;
            else i = n;
            out += ' ';
            continue;
        }
        if (c == '"' || c == '\'') {
            char q = c;
            ++i;
            while (i < n && src[i] != q && src[i] != '\n') {
                if (src[i] == '\\' && i + 1 < n) i += 2;
                else ++i;
            }
            if (i < n && src[i] == q) ++i;
            out += ' ';
            continue;
        }
        out += c;
        ++i;
    }
    return out;
}

bool needsNativeCpp23(const std::string& source) {
    std::string clean = stripCommentsAndStringsForDetect(source);
    const char* markers[] = {
        "<vector>", "<array>", "<tuple>", "<map>", "<unordered_map>", "<set>",
        "<memory>", "<optional>", "<variant>", "<any>", "<functional>",
        "<algorithm>", "<numeric>", "<ranges>", "<concepts>", "<compare>",
        "<span>", "<bit>", "<charconv>", "<string_view>", "<type_traits>",
        "<utility>", "<thread>", "<mutex>", "<atomic>", "<future>",
        "<chrono>", "<filesystem>", "<source_location>", "<format>",
        "<numbers>", "<limits>", "<cstdint>", "<iomanip>", "<expected>",
        "<cmath>", "<cstdio>", "<cstdlib>", "<cstring>", "<cctype>",
        "<climits>", "<cfloat>", "<cassert>", "<sstream>", "<fstream>",
        "<deque>", "<list>", "<queue>", "<stack>", "<bitset>",
        "<random>", "<regex>", "<exception>", "<stdexcept>", "<iterator>", "<typeinfo>",
        "std::", "template<", "template <", "concept ", "consteval ", "constexpr ",
        "static_assert", "requires ", "noexcept", "<=>", "#ifdef", "#elif",
        "#ifndef", "auto [", "auto ", "views::", "ranges::",
        "struct ", "enum ", "typedef ", "virtual ", "override", "nullptr",
        "static_cast", "dynamic_cast", "reinterpret_cast", "const_cast",
        "try ", "catch ", "throw ", "[](", "[&", "[="
    };
    for (const char* m : markers) {
        if (clean.find(m) != std::string::npos) return true;
    }
    return false;
}

static int parseGccErrorLine(const std::string& diag) {
    size_t pos = diag.find(".cpp:");
    if (pos == std::string::npos) return -1;
    pos += 5;
    int ln = 0;
    while (pos < diag.size() && std::isdigit(static_cast<unsigned char>(diag[pos]))) {
        ln = ln * 10 + (diag[pos] - '0');
        ++pos;
    }
    return ln > 0 ? ln : -1;
}

NativeRunResult runNativeCpp23(const std::string& source,
                               const std::string& stdinData,
                               bool compileOnly,
                               bool emitAsm,
                               bool optimize) {
    NativeRunResult res;
    res.compilerPath = findModernCppCompiler();
    if (res.compilerPath.empty()) {
        res.compilerFound = false;
        res.exitCode = 1;
        res.compilerOutput =
            "Error: No C++20/C++23 compiler (GCC 11+ / Clang 14+) found on this system.\n"
            "Install WinLibs GCC (`winget install BrechtSanders.WinLibs.POSIX.UCRT`) to compile full C++20/23 STL programs.\n";
        return res;
    }
    res.compilerFound = true;

    static std::atomic<unsigned long> s_runSeq{0};
    unsigned long seq = ++s_runSeq;
    std::string stem = "zain_native_" + std::to_string(GetCurrentProcessId()) + "_" + std::to_string(seq);

    char tmpDir[MAX_PATH] = {0};
    GetTempPathA(MAX_PATH, tmpDir);
    std::string dir(tmpDir);
    std::string srcPath = dir + stem + ".cpp";
    std::string exePath = dir + stem + ".exe";
    std::string asmPath = dir + stem + ".s";
    std::string inPath  = dir + stem + "_stdin.txt";

    {
        std::ofstream out(srcPath, std::ios::binary);
        out.write(source.data(), static_cast<std::streamsize>(source.size()));
    }
    if (!stdinData.empty()) {
        std::ofstream sin(inPath, std::ios::binary);
        sin.write(stdinData.data(), static_cast<std::streamsize>(stdinData.size()));
    }

    const std::string optFlag = optimize ? "-O2" : "-O0";
    auto t0 = std::chrono::steady_clock::now();
    DWORD compCode = 1;
    bool compTimeout = false;
    std::string compCmd = "\"" + res.compilerPath + "\" -std=c++23 " + optFlag + " -pthread \"" +
                          srcPath + "\" -o \"" + exePath + "\"";
    res.compilerOutput = runHiddenProcess(compCmd, "", compCode, 20000, &compTimeout);
    res.compileMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();

    if (compTimeout) {
        res.timedOut = true;
        res.compilerOutput += "\n[Error] Compilation timed out after 20000 ms.\n";
    }

    if (compCode != 0 || compTimeout) {
        res.compileOk = false;
        res.exitCode = static_cast<int>(compCode);
        res.firstErrorLine = parseGccErrorLine(res.compilerOutput);
        DeleteFileA(srcPath.c_str());
        DeleteFileA(exePath.c_str());
        DeleteFileA(inPath.c_str());
        return res;
    }
    res.compileOk = true;

    if (emitAsm) {
        DWORD asmCode = 1;
        std::string asmCmd = "\"" + res.compilerPath + "\" -std=c++23 " + optFlag + " -S -masm=intel \"" +
                             srcPath + "\" -o \"" + asmPath + "\"";
        runHiddenProcess(asmCmd, "", asmCode, 15000, nullptr);
        if (asmCode == 0) {
            std::ifstream af(asmPath, std::ios::binary);
            std::ostringstream ss;
            ss << af.rdbuf();
            res.asmText = ss.str();
        }
        DeleteFileA(asmPath.c_str());
    }

    if (!compileOnly) {
        // Ensure MinGW/WinLibs runtime DLLs next to g++.exe are on PATH for the child exe
        size_t slash = res.compilerPath.find_last_of("\\/");
        std::string binDir = (slash != std::string::npos) ? res.compilerPath.substr(0, slash) : "";
        std::string oldPath;
        if (!binDir.empty()) {
            DWORD len = GetEnvironmentVariableA("PATH", nullptr, 0);
            if (len > 0) {
                oldPath.resize(len);
                GetEnvironmentVariableA("PATH", &oldPath[0], len);
                if (!oldPath.empty() && oldPath.back() == '\0') oldPath.pop_back();
            }
            std::string newPath = binDir + ";" + oldPath;
            SetEnvironmentVariableA("PATH", newPath.c_str());
        }

        auto r0 = std::chrono::steady_clock::now();
        DWORD runCode = 0;
        bool runTimeout = false;
        res.programOutput = runHiddenProcess("\"" + exePath + "\"",
                                             stdinData.empty() ? "" : inPath,
                                             runCode, 5000, &runTimeout);
        res.runMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - r0).count();
        res.timedOut = runTimeout;
        res.exitCode = static_cast<int>(runCode);
        if (runTimeout) {
            if (!res.programOutput.empty() && res.programOutput.back() != '\n') res.programOutput += '\n';
            res.programOutput += "[Error] Execution timed out after 5000 ms (possible infinite loop).\n";
        }

        if (!binDir.empty()) {
            SetEnvironmentVariableA("PATH", oldPath.c_str());
        }
    }

    DeleteFileA(srcPath.c_str());
    DeleteFileA(exePath.c_str());
    DeleteFileA(inPath.c_str());
    return res;
}
