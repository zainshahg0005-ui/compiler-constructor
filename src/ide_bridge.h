#ifndef IDE_BRIDGE_H
#define IDE_BRIDGE_H

#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

struct StageStatus {
    std::string status = "pending"; // "pending", "ok", "error", "skipped"
    double ms = 0.0;
};

struct PipelineStages {
    StageStatus lex;
    StageStatus parse;
    StageStatus semantic;
    StageStatus optimize;
    StageStatus cfg;
    StageStatus x86;
    StageStatus vm;
};

struct CfgGraphBlock {
    std::string label;
    int opCount = 0;
    std::string termKind; // "br", "cbr", "ret"
    std::string target;
    std::string trueTarget;
    std::string falseTarget;
};

struct CfgGraphFunc {
    std::string name;
    std::vector<CfgGraphBlock> blocks;
};

struct IdeArtifacts {
    bool compiledOk = false;
    bool hasError = false;
    int errorLine = -1;
    int debugLine = -1;
    bool debugging = false;
    bool halted = true;
    int returnValue = 0;
    int warnCount = 0;
    int errCount = 0;
    int macroCount = 0;

    PipelineStages stages;
    std::vector<CfgGraphFunc> cfgGraphs;

    std::string terminalText;
    std::string problemsText;
    std::string cfgIrText;
    std::string asmText;
    std::string astText;
    std::string symbolsText;
    std::string optText;
    std::string debugText;
    std::string macrosText;
};

class IdeSession {
public:
    IdeSession();
    ~IdeSession();

    IdeArtifacts compileAndRun(const std::string& source,
                               const std::string& stdinData,
                               bool optimize,
                               bool compileOnly);

    IdeArtifacts debugStartOrContinue(const std::string& source,
                                      const std::string& stdinData,
                                      const std::unordered_set<int>& breakpoints,
                                      bool optimize);

    IdeArtifacts debugStepLine(const std::string& source,
                               const std::unordered_set<int>& breakpoints);

    void stopDebug();
    bool isDebugging() const;
    std::string buildDebugSnapshotText(const std::unordered_set<int>& breakpoints) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

#endif // IDE_BRIDGE_H
