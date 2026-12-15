#include "ide_bridge.h"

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

#include <algorithm>
#include <chrono>
#include <sstream>

static double elapsedMs(std::chrono::steady_clock::time_point t0) {
    auto t1 = std::chrono::steady_clock::now();
    return std::chrono::duration<double, std::milli>(t1 - t0).count();
}

struct IdeSession::Impl {
    std::unique_ptr<BytecodeProgram> dbgProgram;
    std::unique_ptr<VirtualMachine> dbgVm;
    std::ostringstream dbgStdout;
    IdeArtifacts lastArtifacts;
    bool debugging = false;

    std::string formatDebugState(const VirtualMachine* vm, const std::unordered_set<int>& bps) const {
        std::ostringstream oss;
        if (!vm) {
            oss << "Set breakpoints in gutter or click Debug (F10).\n";
            return oss.str();
        }
        oss << "=== Debugger State ===\n";
        if (vm->isHalted()) {
            oss << "Status: HALTED (exit=" << vm->returnValue() << ", totalSteps=" << vm->steps() << ")\n";
        } else if (vm->isPausedAtBreakpoint()) {
            oss << "Status: PAUSED at Breakpoint (line " << vm->currentLine()
                << ", steps=" << vm->steps() << ")\n";
        } else {
            oss << "Status: STEPPING (line " << vm->currentLine()
                << ", steps=" << vm->steps() << ")\n";
        }

        oss << "Breakpoints: ";
        if (bps.empty()) {
            oss << "None (Press F8 or click gutter to toggle)\n";
        } else {
            std::vector<int> sorted(bps.begin(), bps.end());
            std::sort(sorted.begin(), sorted.end());
            for (size_t i = 0; i < sorted.size(); ++i) {
                if (i > 0) oss << ", ";
                oss << "line " << sorted[i];
            }
            oss << "\n";
        }

        if (!vm->frames().empty() && vm->program()) {
            oss << "\n=== Call Stack & Locals ===\n";
            const auto& frames = vm->frames();
            const auto* prog = vm->program();
            for (int i = static_cast<int>(frames.size()) - 1; i >= 0; --i) {
                const auto& fr = frames[static_cast<size_t>(i)];
                const auto& fn = prog->functions[fr.funcIndex];
                oss << "  #" << i << " " << fn.name << " (ip=" << fr.ip << ")\n";
                for (size_t l = 0; l < fr.locals.size(); ++l) {
                    std::string lname = (l < fn.localNames.size() && !fn.localNames[l].empty())
                        ? fn.localNames[l] : ("slot" + std::to_string(l));
                    if (lname.rfind("__", 0) == 0) continue;
                    oss << "      " << lname << " = " << vm->formatValue(fr.locals[l]) << "\n";
                }
            }
        }

        if (!vm->heapObjects().empty() || !vm->heapArrays().empty()) {
            oss << "\n=== Heap Objects & Arrays ===\n";
            const auto* prog = vm->program();
            for (size_t i = 0; i < vm->heapObjects().size(); ++i) {
                const auto& obj = vm->heapObjects()[i];
                std::string cname = (prog && static_cast<size_t>(obj.classId) < prog->classes.size())
                    ? prog->classes[obj.classId].name : "Class";
                oss << "  <" << cname << "#" << i << "> { ";
                for (size_t f = 0; f < obj.fields.size(); ++f) {
                    if (f > 0) oss << ", ";
                    std::string fname = (prog && f < prog->classes[obj.classId].fieldNames.size())
                        ? prog->classes[obj.classId].fieldNames[f] : ("f" + std::to_string(f));
                    oss << fname << "=" << vm->formatValue(obj.fields[f]);
                }
                oss << " }\n";
            }
            for (size_t i = 0; i < vm->heapArrays().size(); ++i) {
                const auto& arr = vm->heapArrays()[i];
                oss << "  <arr#" << i << "> [";
                for (size_t e = 0; e < arr.elements.size(); ++e) {
                    if (e > 0) oss << ", ";
                    oss << vm->formatValue(arr.elements[e]);
                }
                oss << "]\n";
            }
        }

        oss << "\n";
        vm->dumpProfile(oss);
        return oss.str();
    }

    bool compileInternal(const std::string& source, bool optimize,
                         std::unique_ptr<BytecodeProgram>* outBytecode,
                         IdeArtifacts& art) {
        art = IdeArtifacts();
        art.stages.optimize.status = optimize ? "pending" : "skipped";
        std::string curStage = "lex";
        std::ostringstream probOss;

        try {
            auto t0 = std::chrono::steady_clock::now();
            Lexer lexer(source);
            std::vector<Token> tokens = lexer.tokenize();
            art.stages.lex = {"ok", elapsedMs(t0)};
            art.macroCount = static_cast<int>(lexer.macros().size());

            std::ostringstream macOss;
            for (const auto& inc : lexer.includes()) {
                macOss << "#include <" << inc.header << ">\n";
            }
            for (const auto& kv : lexer.macros()) {
                macOss << "#define " << kv.second.name << " = " << kv.second.body << "\n";
            }
            art.macrosText = macOss.str();

            curStage = "parse";
            t0 = std::chrono::steady_clock::now();
            Parser parser(tokens);
            std::unique_ptr<Program> program = parser.parse();
            art.stages.parse = {"ok", elapsedMs(t0)};

            curStage = "semantic";
            t0 = std::chrono::steady_clock::now();
            SemanticAnalyzer semantic;
            semantic.analyze(*program);
            art.stages.semantic = {"ok", elapsedMs(t0)};

            art.warnCount = static_cast<int>(semantic.warnings().size());
            if (semantic.warnings().empty()) {
                probOss << "0 errors, 0 warnings.\n";
            } else {
                probOss << "0 errors, " << art.warnCount << " warning(s):\n\n";
                for (const auto& w : semantic.warnings()) {
                    probOss << formatCaretDiagnostic(source, w) << "\n";
                }
            }
            art.problemsText = probOss.str();

            std::ostringstream symOss;
            if (!lexer.includes().empty() || !lexer.macros().empty()) {
                symOss << "=== Preprocessor ===\n";
                for (const auto& inc : lexer.includes()) {
                    symOss << "  #include <" << inc.header << "> (line " << inc.line << ")\n";
                }
                for (const auto& kv : lexer.macros()) {
                    symOss << "  #define " << kv.second.name << " = " << kv.second.body
                           << " (line " << kv.second.line << ")\n";
                }
                symOss << "\n";
            }
            semantic.dumpSymbolTable(symOss);
            art.symbolsText = symOss.str();

            curStage = "optimize";
            ConstantFolder optimizer;
            double optMs = 0.0;
            if (optimize) {
                t0 = std::chrono::steady_clock::now();
                optimizer.optimize(*program);
                optMs += elapsedMs(t0);
                art.stages.optimize = {"ok", optMs};
            }

            std::ostringstream astOss;
            AstPrinter::print(*program, astOss);
            art.astText = astOss.str();

            curStage = "cfg";
            t0 = std::chrono::steady_clock::now();
            CfgIrGenerator cfgGen;
            CfgProgram cfg = cfgGen.generate(*program);
            OptStats optStats;
            if (optimize) {
                auto tOpt = std::chrono::steady_clock::now();
                optStats = optimizer.optimizeCfg(cfg);
                art.stages.optimize.ms = optMs + elapsedMs(tOpt);
            }
            art.stages.cfg = {"ok", elapsedMs(t0)};

            std::ostringstream optOss;
            if (!optimize) {
                optOss << "-O2 Optimization disabled.\n";
            } else {
                optimizer.dumpReport(&optStats, optOss);
            }
            art.optText = optOss.str();

            curStage = "x86";
            t0 = std::chrono::steady_clock::now();
            art.asmText = emitX86_64(cfg);
            art.stages.x86 = {"ok", elapsedMs(t0)};

            CodeGenerator codegen;
            auto bc = std::unique_ptr<BytecodeProgram>(new BytecodeProgram(codegen.generate(*program)));

            std::ostringstream irOss;
            irOss << formatCfg(cfg) << "\n";
            bc->dump(irOss);
            art.cfgIrText = irOss.str();

            art.cfgGraphs.clear();
            for (const auto& fname : cfg.functionOrder) {
                const CfgFunction& fn = cfg.functions.at(fname);
                CfgGraphFunc gf;
                gf.name = fname;
                for (const auto& lbl : fn.blockOrder) {
                    const BasicBlock& bb = fn.blocks.at(lbl);
                    CfgGraphBlock gb;
                    gb.label = lbl;
                    gb.opCount = static_cast<int>(bb.ops.size());
                    gb.termKind = bb.terminator.kind;
                    gb.target = bb.terminator.target;
                    gb.trueTarget = bb.terminator.t;
                    gb.falseTarget = bb.terminator.f;
                    gf.blocks.push_back(std::move(gb));
                }
                art.cfgGraphs.push_back(std::move(gf));
            }

            art.compiledOk = true;
            if (outBytecode) *outBytecode = std::move(bc);
            return true;
        } catch (const LexerError& e) {
            art.stages.lex = {"error", 0.0};
            art.errorLine = e.line;
            art.errCount = 1;
            art.hasError = true;
            std::string diagStr = formatCaretDiagnostic(source, e.toDiagnostic());
            art.terminalText = diagStr;
            art.problemsText = diagStr;
        } catch (const ParseError& e) {
            art.stages.parse = {"error", 0.0};
            art.errorLine = e.line;
            art.errCount = 1;
            art.hasError = true;
            std::string diagStr = formatCaretDiagnostic(source, e.toDiagnostic());
            art.terminalText = diagStr;
            art.problemsText = diagStr;
        } catch (const SemanticError& e) {
            art.stages.semantic = {"error", 0.0};
            art.errorLine = e.line;
            art.errCount = 1;
            art.hasError = true;
            std::string diagStr = formatCaretDiagnostic(source, e.toDiagnostic());
            art.terminalText = diagStr;
            art.problemsText = diagStr;
        } catch (const std::exception& e) {
            if (curStage == "cfg") art.stages.cfg = {"error", 0.0};
            else art.stages.x86 = {"error", 0.0};
            art.errCount = 1;
            art.hasError = true;
            art.terminalText = std::string("Internal Error: ") + e.what() + "\n";
            art.problemsText = art.terminalText;
        }
        return false;
    }
};

IdeSession::IdeSession() : impl_(new Impl()) {}
IdeSession::~IdeSession() = default;

void IdeSession::stopDebug() {
    impl_->debugging = false;
    impl_->dbgVm.reset();
    impl_->dbgProgram.reset();
    impl_->lastArtifacts.debugging = false;
    impl_->lastArtifacts.debugLine = -1;
}

bool IdeSession::isDebugging() const {
    return impl_->debugging;
}

std::string IdeSession::buildDebugSnapshotText(const std::unordered_set<int>& breakpoints) const {
    return impl_->formatDebugState(impl_->dbgVm.get(), breakpoints);
}

IdeArtifacts IdeSession::compileAndRun(const std::string& source,
                                       const std::string& stdinData,
                                       bool optimize,
                                       bool compileOnly) {
    stopDebug();
    if (needsNativeCpp23(source)) {
        IdeArtifacts art;
        NativeRunResult nr = runNativeCpp23(source, stdinData, compileOnly, true, optimize);
        art.stages.lex = {"ok", 0.0};
        art.stages.parse = {"ok", 0.0};
        art.stages.semantic = {"ok", 0.0};
        art.stages.optimize = {optimize ? "ok" : "skipped", 0.0};
        art.stages.cfg = {"skipped", 0.0};
        art.asmText = nr.asmText;
        std::string flagsStr = std::string("-std=c++23 ") + (optimize ? "-O2" : "-O0") + " -pthread";
        art.cfgIrText = "Native ISO C++23 Backend:\n  Compiler: " +
                        (nr.compilerPath.empty() ? std::string("(not found)") : nr.compilerPath) +
                        "\n  Flags: " + flagsStr + "\n";
        art.astText = "(Compiled natively via ISO C++23 toolchain)\n";
        art.symbolsText = "(Compiled natively via ISO C++23 toolchain)\n";
        art.optText = optimize
            ? "GCC -O2 native optimization enabled.\n"
            : "GCC -O0 native optimization disabled (-O2 Opt OFF).\n";
        if (!nr.compilerFound || !nr.compileOk) {
            art.stages.x86 = {"error", nr.compileMs};
            art.stages.vm = {"skipped", 0.0};
            art.hasError = true;
            art.errCount = 1;
            art.errorLine = nr.firstErrorLine;
            art.terminalText = nr.compilerOutput;
            art.problemsText = nr.compilerOutput;
            impl_->lastArtifacts = art;
            return art;
        }
        art.stages.x86 = {"ok", nr.compileMs};
        art.compiledOk = true;
        art.problemsText = nr.compilerOutput.empty()
            ? (optimize ? "0 errors, 0 warnings (Native GCC -std=c++23 -O2).\n"
                        : "0 errors, 0 warnings (Native GCC -std=c++23 -O0).\n")
            : nr.compilerOutput;
        if (compileOnly) {
            art.stages.vm = {"skipped", 0.0};
            art.terminalText = "[Native C++23 Build succeeded in " +
                               std::to_string(static_cast<int>(nr.compileMs)) + " ms]\n";
        } else if (nr.timedOut) {
            art.stages.vm = {"error", nr.runMs};
            art.returnValue = nr.exitCode;
            art.hasError = true;
            art.errCount = 1;
            art.terminalText = nr.programOutput;
            art.problemsText = "Runtime Error: Program execution timed out after 5000 ms.\n";
        } else {
            art.stages.vm = {"ok", nr.runMs};
            art.returnValue = nr.exitCode;
            art.hasError = (nr.exitCode != 0);
            art.terminalText = nr.programOutput +
                               "\n[Process exited with status " + std::to_string(nr.exitCode) + "]\n";
        }
        art.debugText = "Native ISO C++23 binary executed.\nCompiler: " + nr.compilerPath +
                        "\nFlags: " + flagsStr +
                        "\nCompile time: " + std::to_string(nr.compileMs) + " ms\nRun time: " +
                        std::to_string(nr.runMs) + " ms\n";
        impl_->lastArtifacts = art;
        return art;
    }

    IdeArtifacts art;
    std::unique_ptr<BytecodeProgram> bc;
    if (!impl_->compileInternal(source, optimize, &bc, art)) {
        impl_->lastArtifacts = art;
        return art;
    }

    if (compileOnly) {
        art.stages.vm = {"skipped", 0.0};
        art.terminalText = "[Build succeeded | 0 errors | " +
                           std::to_string(art.warnCount) + " warning(s)]\n";
        if (art.warnCount > 0) {
            art.terminalText += "\n" + art.problemsText;
        }
        art.debugText = impl_->formatDebugState(nullptr, {});
        impl_->lastArtifacts = art;
        return art;
    }

    VirtualMachine vm;
    std::ostringstream out;
    auto t0 = std::chrono::steady_clock::now();
    try {
        int ret = vm.execute(*bc, out, stdinData);
        art.stages.vm = {"ok", elapsedMs(t0)};
        std::string s = out.str();
        if (s.empty()) {
            s = "[Program finished with exit code " + std::to_string(ret) + " (no output)]\n";
        } else {
            s += "\n[Process exited with status " + std::to_string(ret) + "]\n";
        }
        art.terminalText = s;
        art.returnValue = ret;
        art.halted = true;
        art.debugText = impl_->formatDebugState(&vm, {});
    } catch (const VMRuntimeError& e) {
        art.stages.vm = {"error", elapsedMs(t0)};
        art.errorLine = e.line;
        art.errCount = 1;
        art.hasError = true;
        std::string diagStr = formatCaretDiagnostic(source, e.toDiagnostic());
        art.terminalText = out.str() + (out.str().empty() ? "" : "\n") + diagStr;
        art.problemsText = diagStr;
        art.debugText = impl_->formatDebugState(&vm, {});
    }

    impl_->lastArtifacts = art;
    return art;
}

IdeArtifacts IdeSession::debugStartOrContinue(const std::string& source,
                                              const std::string& stdinData,
                                              const std::unordered_set<int>& breakpoints,
                                              bool optimize) {
    if (!impl_->debugging && needsNativeCpp23(source)) {
        IdeArtifacts art;
        art.stages.lex = {"ok", 0.0};
        art.stages.parse = {"ok", 0.0};
        art.stages.semantic = {"ok", 0.0};
        art.stages.optimize = {"skipped", 0.0};
        art.stages.cfg = {"skipped", 0.0};
        art.stages.x86 = {"skipped", 0.0};
        art.stages.vm = {"skipped", 0.0};
        art.debugging = false;
        art.hasError = true;
        art.errCount = 1;
        art.terminalText =
            "Step-line VM debugging (F10/F11) supports Mini-C++ programs only.\n"
            "This file uses C++20/23 or standard library features executed natively.\n"
            "Click Run (F9) to compile and execute it with the C++23 backend.\n";
        art.problemsText = art.terminalText;
        art.debugText = art.terminalText;
        impl_->lastArtifacts = art;
        return art;
    }
    if (!impl_->debugging || !impl_->dbgVm) {
        IdeArtifacts art;
        std::unique_ptr<BytecodeProgram> bc;
        if (!impl_->compileInternal(source, optimize, &bc, art)) {
            impl_->lastArtifacts = art;
            return art;
        }
        impl_->lastArtifacts = art;
        impl_->dbgProgram = std::move(bc);
        impl_->dbgVm.reset(new VirtualMachine());
        impl_->dbgStdout.str("");
        impl_->dbgStdout.clear();
        impl_->dbgVm->start(*impl_->dbgProgram, stdinData, breakpoints, 300000);
        impl_->debugging = true;
    }

    IdeArtifacts& art = impl_->lastArtifacts;
    auto t0 = std::chrono::steady_clock::now();
    try {
        impl_->dbgVm->setBreakpoints(breakpoints);
        impl_->dbgVm->runUntilPause(impl_->dbgStdout);
        art.stages.vm = {"ok", elapsedMs(t0)};
        art.terminalText = impl_->dbgStdout.str();
        if (impl_->dbgVm->isHalted()) {
            art.terminalText += "\n[Process exited with status " +
                                std::to_string(impl_->dbgVm->returnValue()) + "]\n";
            art.halted = true;
            art.debugging = false;
            art.debugLine = -1;
            art.returnValue = impl_->dbgVm->returnValue();
            impl_->debugging = false;
        } else {
            art.halted = false;
            art.debugging = true;
            art.debugLine = impl_->dbgVm->currentLine();
        }
        art.debugText = impl_->formatDebugState(impl_->dbgVm.get(), breakpoints);
    } catch (const VMRuntimeError& e) {
        art.stages.vm = {"error", elapsedMs(t0)};
        art.errorLine = e.line;
        art.errCount = 1;
        art.hasError = true;
        std::string diagStr = formatCaretDiagnostic(source, e.toDiagnostic());
        art.terminalText = impl_->dbgStdout.str() + "\n" + diagStr;
        art.problemsText = diagStr;
        art.halted = true;
        art.debugging = false;
        art.debugLine = -1;
        art.debugText = impl_->formatDebugState(impl_->dbgVm.get(), breakpoints);
        impl_->debugging = false;
    }
    return art;
}

IdeArtifacts IdeSession::debugStepLine(const std::string& source,
                                       const std::unordered_set<int>& breakpoints) {
    IdeArtifacts& art = impl_->lastArtifacts;
    if (!impl_->debugging || !impl_->dbgVm) {
        return art;
    }
    auto t0 = std::chrono::steady_clock::now();
    try {
        impl_->dbgVm->setBreakpoints(breakpoints);
        impl_->dbgVm->stepLine(impl_->dbgStdout);
        art.stages.vm = {"ok", elapsedMs(t0)};
        art.terminalText = impl_->dbgStdout.str();
        if (impl_->dbgVm->isHalted()) {
            art.terminalText += "\n[Process exited with status " +
                                std::to_string(impl_->dbgVm->returnValue()) + "]\n";
            art.halted = true;
            art.debugging = false;
            art.debugLine = -1;
            art.returnValue = impl_->dbgVm->returnValue();
            impl_->debugging = false;
        } else {
            art.halted = false;
            art.debugging = true;
            art.debugLine = impl_->dbgVm->currentLine();
        }
        art.debugText = impl_->formatDebugState(impl_->dbgVm.get(), breakpoints);
    } catch (const VMRuntimeError& e) {
        art.stages.vm = {"error", elapsedMs(t0)};
        art.errorLine = e.line;
        art.errCount = 1;
        art.hasError = true;
        std::string diagStr = formatCaretDiagnostic(source, e.toDiagnostic());
        art.terminalText = impl_->dbgStdout.str() + "\n" + diagStr;
        art.problemsText = diagStr;
        art.halted = true;
        art.debugging = false;
        art.debugLine = -1;
        art.debugText = impl_->formatDebugState(impl_->dbgVm.get(), breakpoints);
        impl_->debugging = false;
    }
    return art;
}
