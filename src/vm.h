#ifndef VM_H
#define VM_H

#include "bytecode.h"
#include "diagnostic.h"
#include <iostream>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

class VMRuntimeError : public std::runtime_error {
public:
    int line;
    int column;
    std::string code;
    std::string hint;
    VMRuntimeError(const std::string& msg, int line,
                   const std::string& code = "E0400", int column = 1, const std::string& hint = "")
        : std::runtime_error(msg), line(line), column(column), code(code), hint(hint) {}

    Diagnostic toDiagnostic() const {
        return Diagnostic{"error", "Runtime", code, what(), line, column, 1, hint};
    }
};

struct ProfileStats {
    long long calls = 0;
    long long ops = 0;
};

class VirtualMachine {
public:
    struct CallFrame {
        int funcIndex;
        size_t ip;
        std::vector<VMValue> locals;
        int lastBpLine = -1;
    };

    struct HeapObject {
        int classId;
        std::vector<VMValue> fields;
    };

    struct HeapArray {
        DataType elemKind;
        std::vector<VMValue> elements;
    };

    int execute(const BytecodeProgram& program, std::ostream& out = std::cout,
                const std::string& stdinData = "");

    void start(const BytecodeProgram& program, const std::string& stdinData = "",
               const std::unordered_set<int>& breakpoints = {}, size_t maxSteps = 300000);
    bool stepInstruction(std::ostream& out, bool ignoreBreakpoint = false, bool stopAtBreakpoints = true);
    bool stepLine(std::ostream& out);
    void runUntilPause(std::ostream& out);

    void setBreakpoints(const std::unordered_set<int>& bps) { breakpoints_ = bps; }
    bool isHalted() const { return halted_; }
    bool isPausedAtBreakpoint() const { return pausedAtBreakpoint_; }
    int currentLine() const;
    size_t steps() const { return steps_; }
    int returnValue() const { return returnValue_; }

    const std::vector<CallFrame>& frames() const { return frames_; }
    const std::vector<HeapObject>& heapObjects() const { return heapObjects_; }
    const std::vector<HeapArray>& heapArrays() const { return heapArrays_; }
    const std::unordered_map<std::string, ProfileStats>& profile() const { return profile_; }
    const BytecodeProgram* program() const { return program_; }

    std::string formatValue(const VMValue& v) const;
    void dumpProfile(std::ostream& out = std::cout) const;

private:
    static constexpr size_t MAX_CALL_DEPTH = 1000;

    const BytecodeProgram* program_ = nullptr;
    std::vector<VMValue> stack_;
    std::vector<CallFrame> frames_;
    std::vector<HeapObject> heapObjects_;
    std::vector<HeapArray> heapArrays_;
    std::vector<std::string> stdinTokens_;
    size_t stdinIdx_ = 0;
    std::unordered_set<int> breakpoints_;
    std::unordered_map<std::string, ProfileStats> profile_;
    size_t maxSteps_ = 300000;
    size_t steps_ = 0;
    bool halted_ = true;
    bool pausedAtBreakpoint_ = false;
    int returnValue_ = 0;

    VMValue pop(int line);
    void recordCall(const std::string& fnName);
    void recordOp(const std::string& fnName);
};

#endif // VM_H
