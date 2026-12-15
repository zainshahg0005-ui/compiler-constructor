#include "x86_codegen.h"
#include <algorithm>
#include <cmath>
#include <sstream>
#include <unordered_map>
#include <vector>

static std::string replaceAll(std::string s, const std::string& from, const std::string& to) {
    size_t pos = 0;
    while ((pos = s.find(from, pos)) != std::string::npos) {
        s.replace(pos, from.size(), to);
        pos += to.size();
    }
    return s;
}

static std::string escapeAsmString(const std::string& s) {
    std::ostringstream oss;
    oss << "\"";
    for (char c : s) {
        if (c == '\\') oss << "\\\\";
        else if (c == '"') oss << "\\\"";
        else if (c == '\n') oss << "\\n";
        else if (c == '\t') oss << "\\t";
        else oss << c;
    }
    oss << "\"";
    return oss.str();
}

std::string emitX86_64(const CfgProgram& cfgProgram) {
    std::vector<std::string> bodyLines;
    struct StrEntry { std::string id; std::string val; };
    std::vector<StrEntry> strings;
    std::unordered_map<std::string, std::string> stringIds;

    auto internStr = [&](const std::string& s) -> std::string {
        auto it = stringIds.find(s);
        if (it != stringIds.end()) return it->second;
        std::string id = ".LC" + std::to_string(strings.size());
        stringIds[s] = id;
        strings.push_back(StrEntry{id, s});
        return id;
    };

    const std::vector<std::string> argRegs = {"rdi", "rsi", "rdx", "rcx", "r8", "r9"};

    for (const auto& fname : cfgProgram.functionOrder) {
        const CfgFunction& fn = cfgProgram.functions.at(fname);
        std::string safeName = replaceAll(fname, "::", "__");

        std::unordered_map<std::string, std::string> slotMap;
        int stackOffset = 0;
        auto slotOf = [&](const std::string& reg) -> std::string {
            auto it = slotMap.find(reg);
            if (it != slotMap.end()) return it->second;
            stackOffset += 8;
            std::string loc = "[rbp - " + std::to_string(stackOffset) + "]";
            slotMap[reg] = loc;
            return loc;
        };

        for (const auto& p : fn.params) slotOf(p);
        for (const auto& lbl : fn.blockOrder) {
            const BasicBlock& bb = fn.blocks.at(lbl);
            for (const auto& op : bb.ops) {
                if (!op.dest.empty()) slotOf(op.dest);
            }
        }
        int frameSize = std::max(16, ((stackOffset + 15) / 16) * 16);

        bodyLines.push_back("global " + safeName);
        bodyLines.push_back(safeName + ":");
        bodyLines.push_back("    push    rbp");
        bodyLines.push_back("    mov     rbp, rsp");
        bodyLines.push_back("    sub     rsp, " + std::to_string(frameSize));
        for (size_t i = 0; i < fn.params.size() && i < argRegs.size(); ++i) {
            bodyLines.push_back("    mov     qword " + slotOf(fn.params[i]) + ", " + argRegs[i] + "    ; param " + fn.params[i]);
        }

        for (const auto& lbl : fn.blockOrder) {
            const BasicBlock& bb = fn.blocks.at(lbl);
            bodyLines.push_back(".L_" + safeName + "_" + lbl + ":");

            for (const auto& op : bb.ops) {
                if (op.op == "const") {
                    if (op.vtype == "string") {
                        std::string sid = internStr(op.strVal);
                        bodyLines.push_back("    lea     rax, [rel " + sid + "]");
                        bodyLines.push_back("    mov     qword " + slotOf(op.dest) + ", rax");
                    } else if (op.vtype == "double") {
                        std::ostringstream oss;
                        oss << op.doubleVal;
                        bodyLines.push_back("    ; float64 " + oss.str());
                        bodyLines.push_back("    mov     rax, __float64__(" + oss.str() + ")");
                        bodyLines.push_back("    mov     qword " + slotOf(op.dest) + ", rax");
                    } else {
                        int v = (op.vtype == "bool") ? (op.boolVal ? 1 : 0) : op.intVal;
                        bodyLines.push_back("    mov     qword " + slotOf(op.dest) + ", " + std::to_string(v));
                    }
                } else if (op.op == "mov" || op.op == "to_bool") {
                    bodyLines.push_back("    mov     rax, " + slotOf(op.src));
                    bodyLines.push_back("    mov     " + slotOf(op.dest) + ", rax");
                } else if (op.op == "unary") {
                    bodyLines.push_back("    mov     rax, " + slotOf(op.src));
                    if (op.uop == "-") {
                        bodyLines.push_back("    neg     rax");
                    } else {
                        bodyLines.push_back("    cmp     rax, 0");
                        bodyLines.push_back("    sete    al");
                        bodyLines.push_back("    movzx   rax, al");
                    }
                    bodyLines.push_back("    mov     " + slotOf(op.dest) + ", rax");
                } else if (op.op == "binop") {
                    if (op.isDouble) {
                        bodyLines.push_back("    movsd   xmm0, " + slotOf(op.left));
                        if (op.bop == "+" || op.bop == "-" || op.bop == "*" || op.bop == "/") {
                            std::string instr = (op.bop == "+") ? "addsd" :
                                                (op.bop == "-") ? "subsd" :
                                                (op.bop == "*") ? "mulsd" : "divsd";
                            bodyLines.push_back("    " + instr + "   xmm0, " + slotOf(op.right));
                            bodyLines.push_back("    movsd   " + slotOf(op.dest) + ", xmm0");
                        } else {
                            bodyLines.push_back("    ucomisd xmm0, " + slotOf(op.right));
                            std::string cc = (op.bop == "<") ? "b" : (op.bop == "<=") ? "be" :
                                             (op.bop == ">") ? "a" : (op.bop == ">=") ? "ae" :
                                             (op.bop == "!=") ? "ne" : "e";
                            bodyLines.push_back("    set" + cc + "    al");
                            bodyLines.push_back("    movzx   rax, al");
                            bodyLines.push_back("    mov     " + slotOf(op.dest) + ", rax");
                        }
                    } else {
                        bodyLines.push_back("    mov     rax, " + slotOf(op.left));
                        if (op.bop == "+") bodyLines.push_back("    add     rax, " + slotOf(op.right));
                        else if (op.bop == "-") bodyLines.push_back("    sub     rax, " + slotOf(op.right));
                        else if (op.bop == "*") bodyLines.push_back("    imul    rax, " + slotOf(op.right));
                        else if (op.bop == "/" || op.bop == "%") {
                            bodyLines.push_back("    cqo");
                            bodyLines.push_back("    idiv    qword " + slotOf(op.right));
                            if (op.bop == "%") bodyLines.push_back("    mov     rax, rdx");
                        } else {
                            std::string cc = (op.bop == "==") ? "e" : (op.bop == "!=") ? "ne" :
                                             (op.bop == "<") ? "l" : (op.bop == "<=") ? "le" :
                                             (op.bop == ">") ? "g" : "ge";
                            bodyLines.push_back("    cmp     rax, " + slotOf(op.right));
                            bodyLines.push_back("    set" + cc + "    al");
                            bodyLines.push_back("    movzx   rax, al");
                        }
                        bodyLines.push_back("    mov     " + slotOf(op.dest) + ", rax");
                    }
                } else if (op.op == "call" || op.op == "vcall") {
                    std::vector<std::string> callArgs;
                    if (op.op == "vcall") callArgs.push_back(op.obj);
                    callArgs.insert(callArgs.end(), op.args.begin(), op.args.end());
                    for (size_t i = 0; i < callArgs.size() && i < argRegs.size(); ++i) {
                        bodyLines.push_back("    mov     " + argRegs[i] + ", " + slotOf(callArgs[i]));
                    }
                    std::string tgt = (op.op == "call")
                        ? replaceAll(op.callee, "::", "__")
                        : ("__vtable_" + op.method);
                    bodyLines.push_back("    call    " + tgt);
                    if (!op.dest.empty()) {
                        bodyLines.push_back("    mov     " + slotOf(op.dest) + ", rax");
                    }
                } else if (op.op == "new_obj") {
                    bodyLines.push_back("    mov     rdi, 64    ; sizeof(" + op.cls + ")");
                    bodyLines.push_back("    call    zain_alloc");
                    bodyLines.push_back("    mov     " + slotOf(op.dest) + ", rax");
                } else if (op.op == "new_arr") {
                    bodyLines.push_back("    call    zain_alloc_array");
                    bodyLines.push_back("    mov     " + slotOf(op.dest) + ", rax");
                } else if (op.op == "arr_get") {
                    bodyLines.push_back("    mov     rbx, " + slotOf(op.arr));
                    bodyLines.push_back("    mov     rcx, " + slotOf(op.idx));
                    bodyLines.push_back("    mov     rax, [rbx + rcx*8]");
                    bodyLines.push_back("    mov     " + slotOf(op.dest) + ", rax");
                } else if (op.op == "arr_set") {
                    bodyLines.push_back("    mov     rbx, " + slotOf(op.arr));
                    bodyLines.push_back("    mov     rcx, " + slotOf(op.idx));
                    bodyLines.push_back("    mov     rax, " + slotOf(op.src));
                    bodyLines.push_back("    mov     [rbx + rcx*8], rax");
                } else if (op.op == "len") {
                    bodyLines.push_back("    mov     rdi, " + slotOf(op.src));
                    bodyLines.push_back("    call    zain_len");
                    bodyLines.push_back("    mov     " + slotOf(op.dest) + ", rax");
                } else if (op.op == "get_field") {
                    bodyLines.push_back("    mov     rbx, " + slotOf(op.obj));
                    bodyLines.push_back("    mov     rax, [rbx]    ; ." + op.field);
                    bodyLines.push_back("    mov     " + slotOf(op.dest) + ", rax");
                } else if (op.op == "set_field") {
                    bodyLines.push_back("    mov     rbx, " + slotOf(op.obj));
                    bodyLines.push_back("    mov     rax, " + slotOf(op.src));
                    bodyLines.push_back("    mov     [rbx], rax    ; ." + op.field);
                } else if (op.op == "out") {
                    bodyLines.push_back("    mov     rdi, " + slotOf(op.src));
                    bodyLines.push_back(std::string("    call    ") + (op.nl ? "zain_println" : "zain_print"));
                } else if (op.op == "out_nl") {
                    bodyLines.push_back("    call    zain_newline");
                } else if (op.op == "in_read") {
                    bodyLines.push_back("    call    zain_read_" + op.vtype);
                    bodyLines.push_back("    mov     " + slotOf(op.dest) + ", rax");
                }
            }

            const CfgTerminator& term = bb.terminator;
            if (term.present) {
                if (term.kind == "br") {
                    bodyLines.push_back("    jmp     .L_" + safeName + "_" + term.target);
                } else if (term.kind == "cbr") {
                    bodyLines.push_back("    cmp     qword " + slotOf(term.cond) + ", 0");
                    bodyLines.push_back("    jne     .L_" + safeName + "_" + term.t);
                    bodyLines.push_back("    jmp     .L_" + safeName + "_" + term.f);
                } else if (term.kind == "ret") {
                    if (!term.src.empty()) {
                        bodyLines.push_back("    mov     rax, " + slotOf(term.src));
                    } else {
                        bodyLines.push_back("    xor     rax, rax");
                    }
                    bodyLines.push_back("    leave");
                    bodyLines.push_back("    ret");
                }
            }
        }
        bodyLines.push_back("");
    }

    std::ostringstream out;
    out << "; === Intel x86-64 Assembly Output ===\n";
    if (!strings.empty()) {
        out << "section .rodata\n";
        for (const auto& s : strings) {
            out << "    " << s.id << ": db " << escapeAsmString(s.val) << ", 0\n";
        }
        out << "\n";
    }
    out << "section .text\n";
    out << "extern zain_alloc, zain_alloc_array, zain_len, zain_print, zain_println, zain_newline\n\n";
    for (const auto& line : bodyLines) {
        out << line << "\n";
    }
    return out.str();
}
