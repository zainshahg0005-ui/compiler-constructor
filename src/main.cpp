#include "ast.h"
#include "bytecode.h"
#include "cfg_ir.h"
#include "codegen.h"
#include "diagnostic.h"
#include "lexer.h"
#include "optimizer.h"
#include "parser.h"
#include "semantic.h"
#include "vm.h"
#include "x86_codegen.h"
#include "native_cpp.h"

#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <unordered_set>
#include <vector>

struct CliOptions {
    std::string filePath;
    std::string stdinData;
    std::unordered_set<int> breakpoints;
    bool dumpTokens = false;
    bool dumpMacros = false;
    bool dumpAst = false;
    bool dumpSymtab = false;
    bool dumpWarnings = false;
    bool dumpOpt = false;
    bool dumpCfg = false;
    bool dumpAsm = false;
    bool dumpIr = false;
    bool dumpProfile = false;
    bool noOpt = false;
    bool compileOnly = false;
    bool forceNative = false;
    bool vmOnly = false;
};

static void printUsage(const char* progName) {
    std::cout << "Mini-C++ Compiler, CFG/x86-64 Backend & Stack VM\n"
              << "Usage: " << progName << " <source_file> [options]\n\n"
              << "Options:\n"
              << "  --tokens         Print lexer token stream\n"
              << "  --dump-macros    Print preprocessor #include and #define macros\n"
              << "  --dump-ast       Print the Abstract Syntax Tree (after optimization)\n"
              << "  --dump-symtab    Print the Semantic Analyzer Symbol Table\n"
              << "  --dump-warnings  Print compiler warnings (W0101..W0104)\n"
              << "  --dump-opt       Print AST & CFG IR optimization passes and stats\n"
              << "  --dump-cfg       Print Basic-Block Control-Flow Graph IR\n"
              << "  --dump-asm       Print Intel-syntax x86-64 Assembly output\n"
              << "  --dump-ir        Print generated Stack VM Bytecode IR\n"
              << "  --dump-profile   Print VM execution profiler stats\n"
              << "  --stdin <text>   Provide space-separated stdin tokens for cin >>\n"
              << "  --bp <lines>     Comma-separated breakpoint line numbers\n"
              << "  --no-opt         Disable -O2 AST & CFG optimization passes\n"
              << "  --compile-only   Compile and validate without executing on the VM\n"
              << "  --native         Compile and run with native C++23 toolchain\n"
              << "  --vm-only        Force Mini-C++ VM pipeline (disable C++23 auto-detect)\n"
              << "  --help           Show this help message\n";
}

static int runCompilerPipeline(const std::string& source, const CliOptions& opts) {
    if (opts.forceNative || (!opts.vmOnly && needsNativeCpp23(source))) {
        if (opts.dumpTokens || opts.dumpMacros || opts.dumpAst || opts.dumpSymtab ||
            opts.dumpWarnings || opts.dumpOpt || opts.dumpCfg || opts.dumpIr || opts.dumpProfile) {
            std::cerr << "[Note] Mini-C++ VM flags (--tokens, --dump-ast, --dump-cfg, --dump-ir, "
                         "--dump-symtab, --dump-opt, --dump-warnings, --dump-profile) are unavailable "
                         "in native C++23 mode; use --dump-asm for x86-64 assembly.\n";
        }
        NativeRunResult nr = runNativeCpp23(source, opts.stdinData, opts.compileOnly, opts.dumpAsm, !opts.noOpt);
        if (!nr.compilerFound || !nr.compileOk) {
            std::cerr << nr.compilerOutput;
            return nr.exitCode != 0 ? nr.exitCode : 1;
        }
        if (opts.dumpAsm && !nr.asmText.empty()) {
            std::cout << nr.asmText << "\n";
        }
        if (!nr.compilerOutput.empty()) {
            std::cerr << nr.compilerOutput;
        }
        if (!opts.compileOnly) {
            std::cout << nr.programOutput;
            return nr.exitCode;
        }
        return 0;
    }
    try {
        // Stage 1: Lexer & Preprocessor
        Lexer lexer(source);
        std::vector<Token> tokens = lexer.tokenize();

        if (opts.dumpMacros) {
            std::cout << "=== Preprocessor ===\n";
            for (const auto& inc : lexer.includes()) {
                std::cout << "  #include <" << inc.header << "> (line " << inc.line << ")\n";
            }
            for (const auto& kv : lexer.macros()) {
                std::cout << "  #define " << kv.second.name << " = " << kv.second.body
                          << " (line " << kv.second.line << ")\n";
            }
        }

        if (opts.dumpTokens) {
            std::cout << "=== Tokens ===\n";
            for (const auto& tok : tokens) {
                std::cout << "  Line " << tok.line << ":" << tok.column
                          << "  " << tokenTypeToString(tok.type)
                          << "  '" << tok.lexeme << "'";
                if (!tok.fromMacro.empty()) std::cout << "  [macro:" << tok.fromMacro << "]";
                std::cout << "\n";
            }
        }

        // Stage 2: Parser
        Parser parser(tokens);
        std::unique_ptr<Program> program = parser.parse();

        // Stage 3: Semantic Analyzer & Warnings
        SemanticAnalyzer semantic;
        semantic.analyze(*program);

        if (opts.dumpSymtab) {
            semantic.dumpSymbolTable(std::cout);
        }
        if (opts.dumpWarnings) {
            std::cout << "=== Diagnostics & Warnings (" << semantic.warnings().size() << ") ===\n";
            for (const auto& w : semantic.warnings()) {
                std::cout << formatCaretDiagnostic(source, w) << "\n";
            }
        }

        // Stage 4: Multi-Pass Optimizer (AST)
        ConstantFolder optimizer;
        if (!opts.noOpt) {
            optimizer.optimize(*program);
        }

        if (opts.dumpAst) {
            AstPrinter::print(*program, std::cout);
        }

        // Stage 5: Basic-Block CFG IR + IR Optimization + x86-64 Assembly
        CfgIrGenerator cfgGen;
        CfgProgram cfg = cfgGen.generate(*program);
        OptStats optStats;
        if (!opts.noOpt) {
            optStats = optimizer.optimizeCfg(cfg);
        }

        if (opts.dumpOpt) {
            optimizer.dumpReport(opts.noOpt ? nullptr : &optStats, std::cout);
        }
        if (opts.dumpCfg) {
            std::cout << formatCfg(cfg);
        }
        if (opts.dumpAsm) {
            std::cout << emitX86_64(cfg);
        }

        // Stage 6: Stack VM Bytecode Generation
        CodeGenerator codegen;
        BytecodeProgram bytecode = codegen.generate(*program);

        if (opts.dumpIr) {
            bytecode.dump(std::cout);
        }

        // Stage 7: Execution & Profiler
        if (!opts.compileOnly) {
            VirtualMachine vm;
            if (opts.breakpoints.empty()) {
                vm.execute(bytecode, std::cout, opts.stdinData);
            } else {
                vm.start(bytecode, opts.stdinData, opts.breakpoints, 500000);
                while (!vm.isHalted()) {
                    vm.runUntilPause(std::cout);
                    if (vm.isPausedAtBreakpoint()) {
                        std::cout << "[Breakpoint paused at line " << vm.currentLine()
                                  << ", steps=" << vm.steps() << "]\n";
                    }
                }
            }
            if (opts.dumpProfile) {
                vm.dumpProfile(std::cout);
            }
        }
    } catch (const LexerError& e) {
        std::cerr << formatCaretDiagnostic(source, e.toDiagnostic());
        return 2;
    } catch (const ParseError& e) {
        std::cerr << formatCaretDiagnostic(source, e.toDiagnostic());
        return 3;
    } catch (const SemanticError& e) {
        std::cerr << formatCaretDiagnostic(source, e.toDiagnostic());
        return 4;
    } catch (const VMRuntimeError& e) {
        std::cerr << formatCaretDiagnostic(source, e.toDiagnostic());
        return 5;
    } catch (const std::exception& e) {
        std::cerr << "Internal Error: " << e.what() << "\n";
        return 1;
    }

    return 0;
}

static void runInteractiveMode() {
    std::cout << "=========================================\n"
              << "  Mini-C++ Compiler, CFG/x86-64 & Stack VM\n"
              << "=========================================\n"
              << "Tip: You can also run from terminal:\n"
              << "  minicpp.exe <file.mc> [--dump-ast] [--dump-cfg] [--dump-asm] [--dump-ir]\n\n";

    CliOptions opts;
    while (true) {
        std::cout << "\nOptions: [1] Run a .mc/.cpp file  [2] Type code  [3] Toggle dumps (AST/SymTab/CFG/ASM/IR="
                  << (opts.dumpAst ? "ON" : "OFF") << ")  [4] Exit\n"
                  << "Choose (1-4): ";

        std::string choice;
        if (!std::getline(std::cin, choice)) break;

        if (choice == "4" || choice == "exit" || choice == "quit") {
            break;
        } else if (choice == "3") {
            bool next = !opts.dumpAst;
            opts.dumpAst = next;
            opts.dumpSymtab = next;
            opts.dumpCfg = next;
            opts.dumpAsm = next;
            opts.dumpIr = next;
            opts.dumpOpt = next;
            opts.dumpWarnings = next;
            opts.dumpProfile = next;
            std::cout << "Toggled compiler dumps " << (next ? "ON" : "OFF") << ".\n";
        } else if (choice == "1") {
            std::cout << "Enter file path (or drag & drop file here): ";
            std::string path;
            if (!std::getline(std::cin, path)) break;
            if (path.size() >= 2 && path.front() == '"' && path.back() == '"') {
                path = path.substr(1, path.size() - 2);
            }
            std::ifstream inFile(path);
            if (!inFile) {
                std::cerr << "Error: Could not open file '" << path << "'.\n";
                continue;
            }
            std::ostringstream buffer;
            buffer << inFile.rdbuf();
            std::cout << "\n--- Output ---\n";
            runCompilerPipeline(buffer.str(), opts);
        } else if (choice == "2") {
            std::cout << "Enter Mini-C++ code (type 'END' on a new line to compile & run):\n";
            std::ostringstream code;
            std::string line;
            while (std::getline(std::cin, line)) {
                if (line == "END") break;
                code << line << "\n";
            }
            std::cout << "\n--- Output ---\n";
            runCompilerPipeline(code.str(), opts);
        } else {
            std::cout << "Invalid choice. Please enter 1, 2, 3, or 4.\n";
        }
    }
}

int main(int argc, char* argv[]) {
    if (argc < 2) {
        runInteractiveMode();
        return 0;
    }

    CliOptions opts;
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--help" || arg == "-h") {
            printUsage(argv[0]);
            return 0;
        } else if (arg == "--tokens") {
            opts.dumpTokens = true;
        } else if (arg == "--dump-macros") {
            opts.dumpMacros = true;
        } else if (arg == "--dump-ast") {
            opts.dumpAst = true;
        } else if (arg == "--dump-symtab") {
            opts.dumpSymtab = true;
        } else if (arg == "--dump-warnings") {
            opts.dumpWarnings = true;
        } else if (arg == "--dump-opt") {
            opts.dumpOpt = true;
        } else if (arg == "--dump-cfg") {
            opts.dumpCfg = true;
        } else if (arg == "--dump-asm") {
            opts.dumpAsm = true;
        } else if (arg == "--dump-ir") {
            opts.dumpIr = true;
        } else if (arg == "--dump-profile") {
            opts.dumpProfile = true;
        } else if (arg == "--no-opt") {
            opts.noOpt = true;
        } else if (arg == "--compile-only") {
            opts.compileOnly = true;
        } else if (arg == "--native" || arg == "--std=c++23") {
            opts.forceNative = true;
        } else if (arg == "--vm-only") {
            opts.vmOnly = true;
        } else if (arg == "--stdin" && i + 1 < argc) {
            opts.stdinData = argv[++i];
        } else if (arg == "--bp" && i + 1 < argc) {
            std::stringstream ss(argv[++i]);
            std::string item;
            while (std::getline(ss, item, ',')) {
                if (!item.empty()) opts.breakpoints.insert(std::stoi(item));
            }
        } else if (!arg.empty() && arg[0] == '-') {
            std::cerr << "Unknown option: " << arg << "\n";
            return 1;
        } else {
            opts.filePath = arg;
        }
    }

    if (opts.filePath.empty()) {
        std::cerr << "Error: No source file specified.\n";
        return 1;
    }

    std::ifstream inFile(opts.filePath);
    if (!inFile) {
        std::cerr << "Error: Could not open file '" << opts.filePath << "'.\n";
        return 1;
    }

    std::ostringstream buffer;
    buffer << inFile.rdbuf();
    return runCompilerPipeline(buffer.str(), opts);
}
