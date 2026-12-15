#define NOMINMAX
#define _WIN32_WINNT 0x0601
#define _WIN32_IE 0x0600
#define _RICHEDIT_VER 0x0300
#include <windows.h>
#include <objidl.h>
#include <commctrl.h>
#include <commdlg.h>
#include <richedit.h>
#include <gdiplus.h>

#ifndef CFM_BACKCOLOR
#define CFM_BACKCOLOR 0x04000000
#endif
#ifndef EM_SETCUEBANNER
#define EM_SETCUEBANNER 0x1501
#endif

#include "ide_bridge.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <string>
#include <unordered_set>
#include <vector>

namespace {

// Control IDs
constexpr int ID_EDITOR         = 101;
constexpr int ID_OUTPUT         = 102;
constexpr int ID_GUTTER         = 103;
constexpr int ID_SIDE_LIST      = 104;
constexpr int ID_STDIN_EDIT     = 106;
constexpr int ID_PIPE_BAR       = 107;
constexpr int ID_STATUS_BAR     = 108;
constexpr int ID_CFG_GRAPH      = 109;
constexpr int ID_EXIT_BADGE     = 110;

// Topbar & Action Buttons
constexpr int ID_BTN_PALETTE    = 200;
constexpr int ID_BTN_RUN        = 201;
constexpr int ID_BTN_BUILD      = 202;
constexpr int ID_BTN_DEBUG      = 203;
constexpr int ID_BTN_STEP       = 204;
constexpr int ID_BTN_CONT       = 205;
constexpr int ID_BTN_STOP       = 206;
constexpr int ID_BTN_OPT        = 207;
constexpr int ID_BTN_CHEATSHEET = 208;
constexpr int ID_BTN_OPEN       = 209;
constexpr int ID_BTN_SAVE       = 210;
constexpr int ID_BTN_NEW_TAB    = 211;
constexpr int ID_BTN_BP         = 212;
constexpr int ID_BTN_CLEAR_TERM = 213;

// Activity Rail
constexpr int ID_RAIL_FILES     = 220;
constexpr int ID_RAIL_OUTLINE   = 221;
constexpr int ID_RAIL_SNIPPETS  = 222;

// Quick Snippet Chips
constexpr int ID_CHIP_BASE      = 230; // 230..235

// Editor Tabs (up to 8 dynamic tabs)
constexpr int ID_ED_TAB_BASE    = 250; // 250..257

// Inspector Tabs (8)
constexpr int ID_INSP_TAB_BASE  = 301; // 301..308

constexpr UINT_PTR TIMER_SYNTAX = 1;

// Dark Carbon UI Palette
constexpr COLORREF COL_BG_VOID      = RGB(8, 8, 10);       // #08080A
constexpr COLORREF COL_BG_RAIL      = RGB(10, 10, 13);     // #0A0A0D
constexpr COLORREF COL_BG_BASE      = RGB(12, 12, 15);     // #0C0C0F
constexpr COLORREF COL_BG_SURFACE   = RGB(18, 18, 22);     // #121216
constexpr COLORREF COL_BG_BTN       = RGB(24, 24, 29);     // #18181D
constexpr COLORREF COL_BG_HOVER     = RGB(32, 32, 40);     // #202028
constexpr COLORREF COL_BG_PILL      = RGB(25, 25, 31);     // #19191F
constexpr COLORREF COL_BG_CUR_LINE  = RGB(21, 21, 28);     // #15151C
constexpr COLORREF COL_BORDER       = RGB(30, 30, 36);     // #1E1E24
constexpr COLORREF COL_BORDER_STR   = RGB(43, 43, 52);     // #2B2B34

constexpr COLORREF COL_TEXT_MAIN    = RGB(228, 228, 231);  // #E4E4E7
constexpr COLORREF COL_TEXT_SUB     = RGB(161, 161, 170);  // #A1A1AA
constexpr COLORREF COL_TEXT_DIM     = RGB(100, 100, 112);  // #646470

constexpr COLORREF COL_ACCENT       = RGB(59, 130, 246);   // #3B82F6
constexpr COLORREF COL_ACCENT_HOV   = RGB(37, 99, 235);    // #2563EB
constexpr COLORREF COL_OK           = RGB(34, 197, 94);    // #22C55E
constexpr COLORREF COL_OK_BG        = RGB(14, 38, 24);     // #0E2618
constexpr COLORREF COL_WARN         = RGB(234, 179, 8);    // #EAB308
constexpr COLORREF COL_ERR          = RGB(239, 68, 68);    // #EF4444
constexpr COLORREF COL_ERR_BG       = RGB(44, 17, 20);     // #2C1114
constexpr COLORREF COL_ERR_OUT      = RGB(252, 165, 165);  // #FCA5A5
constexpr COLORREF COL_BG_ERR_LINE  = RGB(50, 18, 22);
constexpr COLORREF COL_BG_DBG_LINE  = RGB(18, 35, 62);

// Syntax Highlighting Colors
constexpr COLORREF COL_SYN_KW       = RGB(121, 192, 255);  // #79C0FF
constexpr COLORREF COL_SYN_CTRL     = RGB(196, 181, 253);  // #C4B5FD
constexpr COLORREF COL_SYN_TYPE     = RGB(126, 231, 135);  // #7EE787
constexpr COLORREF COL_SYN_STR      = RGB(214, 184, 141);  // #D6B88D
constexpr COLORREF COL_SYN_NUM      = RGB(181, 206, 168);  // #B5CEA8
constexpr COLORREF COL_SYN_COM      = RGB(92, 96, 108);    // #5C606C
constexpr COLORREF COL_SYN_PRE      = RGB(128, 134, 148);  // #808694

struct BuiltinExample {
    const char* id;
    const char* title;
    const char* filename;
    const char* stdinText;
    const char* code;
};

static const BuiltinExample BUILTIN_EXAMPLES[] = {
    {
        "modern_suite",
        "Modern C++ Showcase",
        "showcase.cpp",
        "",
        "#include <iostream>\r\n"
        "#define TAX_RATE 0.15\r\n"
        "#define SCALE 2\r\n"
        "using namespace std;\r\n\r\n"
        "class Metric {\r\n"
        "private:\r\n"
        "    string label;\r\n"
        "public:\r\n"
        "    Metric(string lbl) {\r\n"
        "        this->label = lbl;\r\n"
        "    }\r\n"
        "    string getLabel() {\r\n"
        "        return label;\r\n"
        "    }\r\n"
        "};\r\n\r\n"
        "double applyTax(double amount, double rate = TAX_RATE) {\r\n"
        "    return amount + amount * rate;\r\n"
        "}\r\n\r\n"
        "int main() {\r\n"
        "    Metric m(\"Batch Total\");\r\n"
        "    int items[] = {12, 7, 19, 4, 15};\r\n"
        "    int sum = 0;\r\n\r\n"
        "    for (int i = 0; i < items.size(); i++) {\r\n"
        "        sum += items[i];\r\n"
        "    }\r\n\r\n"
        "    int bonus = (sum > 50) ? 10 : 0;\r\n"
        "    double total = applyTax((sum + bonus) * SCALE);\r\n\r\n"
        "    switch (items.size()) {\r\n"
        "        case 5:\r\n"
        "            cout << m.getLabel() << \": \" << total << endl;\r\n"
        "            break;\r\n"
        "        default:\r\n"
        "            cout << \"Unexpected size\" << endl;\r\n"
        "            break;\r\n"
        "    }\r\n"
        "    return 0;\r\n"
        "}\r\n"
    },
    {
        "oop_hierarchy",
        "OOP & Virtual Dispatch",
        "geometry.cpp",
        "",
        "#include <iostream>\r\n"
        "using namespace std;\r\n\r\n"
        "class Shape {\r\n"
        "private:\r\n"
        "    int id;\r\n"
        "public:\r\n"
        "    void setId(int newId) { id = newId; }\r\n"
        "    int getId() { return id; }\r\n"
        "    int area() { return 0; }\r\n"
        "};\r\n\r\n"
        "class Rectangle : public Shape {\r\n"
        "public:\r\n"
        "    int width;\r\n"
        "    int height;\r\n"
        "    Rectangle(int w, int h) {\r\n"
        "        this->width = w;\r\n"
        "        this->height = h;\r\n"
        "    }\r\n"
        "    int area() { return width * height; }\r\n"
        "    void scale(int factor) { width *= factor; height *= factor; }\r\n"
        "};\r\n\r\n"
        "int main() {\r\n"
        "    Rectangle r(5, 3);\r\n"
        "    r.setId(42);\r\n"
        "    cout << \"ID: \" << r.getId() << endl;\r\n"
        "    cout << \"Area: \" << r.area() << endl;\r\n"
        "    r.scale(2);\r\n"
        "    cout << \"Scaled Area: \" << r.area() << endl;\r\n\r\n"
        "    int oddSum = 0;\r\n"
        "    for (int i = 1; i <= 10; i++) {\r\n"
        "        if (i % 2 == 0) continue;\r\n"
        "        if (i > 7) break;\r\n"
        "        oddSum += i;\r\n"
        "    }\r\n"
        "    cout << \"Odd sum <= 7: \" << oddSum << endl;\r\n"
        "    return 0;\r\n"
        "}\r\n"
    },
    {
        "sorting_arrays",
        "Array Sort & Search",
        "sort.cpp",
        "",
        "#include <iostream>\r\n"
        "using namespace std;\r\n\r\n"
        "void bubbleSort(int arr[], int n) {\r\n"
        "    for (int i = 0; i < n - 1; i++) {\r\n"
        "        for (int j = 0; j < n - i - 1; j++) {\r\n"
        "            if (arr[j] > arr[j + 1]) {\r\n"
        "                int tmp = arr[j];\r\n"
        "                arr[j] = arr[j + 1];\r\n"
        "                arr[j + 1] = tmp;\r\n"
        "            }\r\n"
        "        }\r\n"
        "    }\r\n"
        "}\r\n\r\n"
        "int main() {\r\n"
        "    int data[] = {42, 17, 9, 88, 23, 5};\r\n"
        "    int n = data.size();\r\n"
        "    bubbleSort(data, n);\r\n"
        "    cout << \"Sorted: \";\r\n"
        "    for (int i = 0; i < n; i++) {\r\n"
        "        cout << data[i];\r\n"
        "        if (i < n - 1) cout << \", \";\r\n"
        "    }\r\n"
        "    cout << endl;\r\n"
        "    return 0;\r\n"
        "}\r\n"
    },
    {
        "optimizer_warnings",
        "Optimizer & Diagnostics",
        "optimize.cpp",
        "",
        "#include <iostream>\r\n"
        "using namespace std;\r\n\r\n"
        "int main() {\r\n"
        "    int unusedVar = 99;\r\n"
        "    int a = (3 + 4) * 2;\r\n"
        "    int b = a + 0;\r\n"
        "    bool flag = (10 > 5) && true;\r\n\r\n"
        "    if (flag) {\r\n"
        "        cout << \"Folded result: \" << b << endl;\r\n"
        "    } else {\r\n"
        "        cout << \"Dead branch\" << endl;\r\n"
        "    }\r\n\r\n"
        "    return 0;\r\n"
        "    cout << \"Unreachable statement\" << endl;\r\n"
        "}\r\n"
    },
    {
        "interactive_do",
        "cin >> & do-while",
        "interactive.cpp",
        "4 12",
        "#include <iostream>\r\n"
        "using namespace std;\r\n\r\n"
        "int power(int base, int exp = 2) {\r\n"
        "    int res = 1;\r\n"
        "    int i = 0;\r\n"
        "    if (exp == 0) return 1;\r\n"
        "    do {\r\n"
        "        res *= base;\r\n"
        "        i++;\r\n"
        "    } while (i < exp);\r\n"
        "    return res;\r\n"
        "}\r\n\r\n"
        "int main() {\r\n"
        "    int x;\r\n"
        "    int y;\r\n"
        "    cin >> x >> y;\r\n"
        "    cout << \"power(\" << x << \") = \" << power(x) << endl;\r\n"
        "    cout << \"power(\" << x << \", 3) = \" << power(x, 3) << endl;\r\n"
        "    cout << \"average = \" << ((x + y) / 2.0) << endl;\r\n"
        "    return 0;\r\n"
        "}\r\n"
    },
    {
        "cpp23_suite",
        "C++20/23 Full Test Suite",
        "modern_cpp23_suite.cpp",
        "",
        ""
    }
};

struct SnippetDef {
    const char* key;
    const char* label;
    const char* tag;
    const char* code;
};

static const SnippetDef SNIPPETS[] = {
    {"main",   "main() Skeleton",     "I/O",  "#include <iostream>\r\nusing namespace std;\r\n\r\nint main() {\r\n    cout << \"Hello, World!\" << endl;\r\n    return 0;\r\n}\r\n"},
    {"class",  "Class + Inheritance", "OOP",  "class Shape {\r\nprivate:\r\n    int id;\r\npublic:\r\n    Shape(int i) { this->id = i; }\r\n    int getId() { return id; }\r\n};\r\n\r\nclass Rect : public Shape {\r\npublic:\r\n    int w, h;\r\n    Rect(int i, int width, int height) {\r\n        this->w = width;\r\n        this->h = height;\r\n    }\r\n    int area() { return w * h; }\r\n};\r\n"},
    {"for",    "For Loop",            "ctrl", "for (int i = 0; i < 10; i++) {\r\n    cout << i << endl;\r\n}\r\n"},
    {"switch", "Switch / Case",       "ctrl", "switch (x) {\r\n    case 1:\r\n        cout << \"One\" << endl;\r\n        break;\r\n    default:\r\n        cout << \"Other\" << endl;\r\n        break;\r\n}\r\n"},
    {"array",  "Array + .size() Loop","data", "int arr[] = {10, 20, 30, 40};\r\nfor (int i = 0; i < arr.size(); i++) {\r\n    cout << arr[i] << endl;\r\n}\r\n"},
    {"func",   "Function w/ Default", "fn",   "double calc(double x, double factor = 1.5) {\r\n    return x * factor;\r\n}\r\n"},
    {"ctor",   "Constructor + this->", "OOP", "class Item {\r\nprivate:\r\n    int value;\r\npublic:\r\n    Item(int v) { this->value = v; }\r\n    int getValue() { return this->value; }\r\n};\r\n"},
    {"while",  "While Loop",          "ctrl", "int i = 0;\r\nwhile (i < 5) {\r\n    cout << i << endl;\r\n    i++;\r\n}\r\n"},
    {"dowhile","Do-While Loop",       "ctrl", "int i = 0;\r\ndo {\r\n    cout << i << endl;\r\n    i++;\r\n} while (i < 5);\r\n"},
    {"cout",   "cout & cin Block",    "I/O",  "int val;\r\ncin >> val;\r\ncout << \"Got: \" << val << endl;\r\n"},
    {"macro",  "#define Macro",       "pre",  "#define MAX_ITEMS 10\r\n"}
};

struct EditorTab {
    std::string title;
    std::string filePath;
    std::string code;
    std::string stdinText;
    std::unordered_set<int> breakpoints;
    bool dirty = false;
};

struct SideItemAction {
    int exampleIdx = -1;
    int jumpLine = 0;
    int snippetIdx = -1;
};

// Window handles
HWND g_hwndMain       = nullptr;
HWND g_btnPalette     = nullptr;
HWND g_btnRun         = nullptr;
HWND g_btnBuild       = nullptr;
HWND g_btnDebug       = nullptr;
HWND g_btnStep        = nullptr;
HWND g_btnCont        = nullptr;
HWND g_btnStop        = nullptr;
HWND g_btnOpt         = nullptr;
HWND g_btnCheat       = nullptr;
HWND g_btnOpen        = nullptr;
HWND g_btnSave        = nullptr;

HWND g_railBtns[3]    = {};
HWND g_lblSideHdr     = nullptr;
HWND g_btnNewTab      = nullptr;
HWND g_lblSideSub1    = nullptr;
HWND g_hwndSideList   = nullptr;
HWND g_lblSideSub2    = nullptr;
HWND g_chipBtns[6]    = {};

HWND g_edTabBtns[8]   = {};
HWND g_hwndGutter     = nullptr;
HWND g_hwndEditor     = nullptr;
HWND g_lblStdinTag    = nullptr;
HWND g_hwndStdin      = nullptr;

HWND g_hwndPipeBar    = nullptr;
HWND g_inspTabBtns[8] = {};
HWND g_lblPaneBar     = nullptr;
HWND g_btnClearTerm   = nullptr;
HWND g_btnBpQuick     = nullptr;
HWND g_hwndCfgGraph   = nullptr;
HWND g_hwndOutput     = nullptr;
HWND g_hwndExitBadge  = nullptr;
HWND g_hwndStatusBar  = nullptr;

HWND g_hwndCheatWin   = nullptr;
HWND g_hwndPaletteWin = nullptr;

HFONT  g_fontUi       = nullptr;
HFONT  g_fontBold     = nullptr;
HFONT  g_fontSmall    = nullptr;
HFONT  g_fontCode     = nullptr;
std::string g_codeFontName = "Consolas";

HBRUSH g_brVoid       = nullptr;
HBRUSH g_brRail       = nullptr;
HBRUSH g_brBase       = nullptr;
HBRUSH g_brSurface    = nullptr;
HBRUSH g_brBorder     = nullptr;

// State
std::vector<EditorTab> g_tabs;
int g_activeEdTab = 0;
int g_sideView = 0; // 0=Workspace, 1=Outline, 2=Snippets
int g_activeInspTab = 0; // 0..7
bool g_optO2 = true;
bool g_isHighlighting = false;
int g_errorLine = -1;
int g_debugLine = -1;
int g_prevCurLine = -1;
std::string g_statusMsg = "Ready";
std::string g_startupFilePath;
double g_splitRatio = 0.54;
bool g_draggingSplit = false;
RECT g_rectSplit = {};
double g_dpiScale = 1.0;

// Hover tracking
HWND g_hoverHwnd = nullptr;
int g_hoverSideIdx = -1;
WNDPROC g_origListProc = nullptr;
WNDPROC g_origStdinProc = nullptr;

IdeArtifacts g_artifacts;
IdeSession g_session;
std::vector<SideItemAction> g_sideActions;

std::string getSettingsPath() {
    char buf[MAX_PATH] = {0};
    DWORD n = GetEnvironmentVariableA("APPDATA", buf, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return "";
    std::string dir = std::string(buf) + "\\Zaincompiler";
    CreateDirectoryA(dir.c_str(), nullptr);
    return dir + "\\settings.ini";
}

void loadUserSettings() {
    std::string path = getSettingsPath();
    if (path.empty()) return;
    std::ifstream in(path);
    if (!in) return;
    std::string line;
    while (std::getline(in, line)) {
        if (line.rfind("optO2=", 0) == 0) {
            g_optO2 = (line.substr(6) != "0");
        } else if (line.rfind("splitRatio=", 0) == 0) {
            double r = std::atof(line.substr(11).c_str());
            if (r >= 0.28 && r <= 0.72) g_splitRatio = r;
        }
    }
}

void saveUserSettings() {
    std::string path = getSettingsPath();
    if (path.empty()) return;
    std::ofstream out(path, std::ios::binary);
    if (!out) return;
    out << "optO2=" << (g_optO2 ? 1 : 0) << "\n";
    out << "splitRatio=" << g_splitRatio << "\n";
}

// DPI scaling helper
inline int S(int px) {
    return static_cast<int>(std::lround(px * g_dpiScale));
}

inline Gdiplus::Color gpCol(COLORREF c, BYTE a = 255) {
    return Gdiplus::Color(a, GetRValue(c), GetGValue(c), GetBValue(c));
}

void addRoundedRectPath(Gdiplus::GraphicsPath& path, Gdiplus::REAL x, Gdiplus::REAL y,
                        Gdiplus::REAL w, Gdiplus::REAL h, Gdiplus::REAL r) {
    Gdiplus::REAL d = r * 2.0f;
    if (d > w) d = w;
    if (d > h) d = h;
    if (r <= 0.5f) {
        path.AddRectangle(Gdiplus::RectF(x, y, w, h));
        return;
    }
    path.AddArc(x, y, d, d, 180.0f, 90.0f);
    path.AddArc(x + w - d, y, d, d, 270.0f, 90.0f);
    path.AddArc(x + w - d, y + h - d, d, d, 0.0f, 90.0f);
    path.AddArc(x, y + h - d, d, d, 90.0f, 90.0f);
    path.CloseFigure();
}

void fillRoundedRect(Gdiplus::Graphics& g, Gdiplus::REAL x, Gdiplus::REAL y,
                     Gdiplus::REAL w, Gdiplus::REAL h, Gdiplus::REAL r,
                     Gdiplus::Color fill, Gdiplus::Color stroke, float strokeW = 1.0f) {
    Gdiplus::GraphicsPath path;
    addRoundedRectPath(path, x, y, w, h, r);
    Gdiplus::SolidBrush br(fill);
    g.FillPath(&br, &path);
    if (stroke.GetA() > 0 && strokeW > 0.0f) {
        Gdiplus::Pen pen(stroke, strokeW);
        g.DrawPath(&pen, &path);
    }
}

void addTopRoundedTabPath(Gdiplus::GraphicsPath& path, Gdiplus::REAL x, Gdiplus::REAL y,
                          Gdiplus::REAL w, Gdiplus::REAL h, Gdiplus::REAL r) {
    Gdiplus::REAL d = r * 2.0f;
    path.StartFigure();
    path.AddLine(x, y + h, x, y + r);
    path.AddArc(x, y, d, d, 180.0f, 90.0f);
    path.AddLine(x + r, y, x + w - r, y);
    path.AddArc(x + w - d, y, d, d, 270.0f, 90.0f);
    path.AddLine(x + w, y + r, x + w, y + h);
    path.CloseFigure();
}

// Forward declarations
void layoutControls(int w, int h);
void applySyntaxHighlighting();
void updateGutter();
void refreshSidebarList();
void showActiveInspTab();
void refreshAllChrome();
void closeTabAt(int idx);
void drawVectorIcon(Gdiplus::Graphics& g, int id, float cx, float cy, COLORREF col, bool isActive = false);

std::string normalizeCrLf(const std::string& text) {
    std::string out;
    out.reserve(text.size() + 64);
    for (size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '\n' && (i == 0 || text[i - 1] != '\r')) out += "\r\n";
        else out += text[i];
    }
    return out;
}

std::string stripCr(const std::string& text) {
    std::string out;
    out.reserve(text.size());
    for (char c : text) if (c != '\r') out += c;
    return out;
}

std::string getWinText(HWND hwnd) {
    int len = GetWindowTextLengthA(hwnd);
    if (len <= 0) return "";
    std::string buf(static_cast<size_t>(len) + 1, '\0');
    GetWindowTextA(hwnd, &buf[0], len + 1);
    buf.resize(static_cast<size_t>(len));
    return buf;
}

std::string basenameOf(const std::string& path) {
    if (path.empty()) return "untitled.cpp";
    size_t pos = path.find_last_of("\\/");
    return (pos == std::string::npos) ? path : path.substr(pos + 1);
}

bool saveTextFile(const std::string& path, const std::string& content) {
    std::ofstream out(path, std::ios::binary);
    if (!out) return false;
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
    return out.good();
}

static int CALLBACK enumFontCb(const LOGFONTA*, const TEXTMETRICA*, DWORD, LPARAM lp) {
    *reinterpret_cast<bool*>(lp) = true;
    return 0;
}

bool isFontInstalled(const char* name) {
    HDC hdc = GetDC(nullptr);
    LOGFONTA lf = {};
    lf.lfCharSet = DEFAULT_CHARSET;
    std::snprintf(lf.lfFaceName, LF_FACESIZE, "%s", name);
    bool found = false;
    EnumFontFamiliesExA(hdc, &lf, enumFontCb, reinterpret_cast<LPARAM>(&found), 0);
    ReleaseDC(nullptr, hdc);
    return found;
}

EditorTab& curTab() {
    if (g_tabs.empty()) {
        g_tabs.push_back(EditorTab{"main.cpp", "", SNIPPETS[0].code, "", {}});
        g_activeEdTab = 0;
    }
    if (g_activeEdTab < 0 || g_activeEdTab >= static_cast<int>(g_tabs.size())) g_activeEdTab = 0;
    return g_tabs[static_cast<size_t>(g_activeEdTab)];
}

void syncActiveTabFromUi() {
    if (g_tabs.empty() || !g_hwndEditor) return;
    curTab().code = getWinText(g_hwndEditor);
    if (g_hwndStdin) curTab().stdinText = getWinText(g_hwndStdin);
}

void loadActiveTabIntoUi() {
    g_isHighlighting = true;
    SetWindowTextA(g_hwndEditor, curTab().code.c_str());
    SetWindowTextA(g_hwndStdin, curTab().stdinText.c_str());
    g_isHighlighting = false;
    g_errorLine = -1;
    g_debugLine = -1;
    g_prevCurLine = -1;
    applySyntaxHighlighting();
    refreshAllChrome();
}

void setRichRangeColor(HWND hwnd, int start, int end, COLORREF fg, COLORREF bg = COL_BG_VOID,
                       bool bold = false, bool italic = false) {
    CHARRANGE cr = {start, end};
    SendMessageA(hwnd, EM_EXSETSEL, 0, reinterpret_cast<LPARAM>(&cr));

    CHARFORMAT2A cf = {};
    cf.cbSize = sizeof(cf);
    cf.dwMask = CFM_COLOR | CFM_BACKCOLOR | CFM_BOLD | CFM_ITALIC;
    cf.crTextColor = fg;
    cf.crBackColor = bg;
    if (bold) cf.dwEffects |= CFE_BOLD;
    if (italic) cf.dwEffects |= CFE_ITALIC;
    SendMessageA(hwnd, EM_SETCHARFORMAT, SCF_SELECTION, reinterpret_cast<LPARAM>(&cf));
}

void setRichLineBg(HWND hwnd, int line1Based, COLORREF bg) {
    if (!hwnd || line1Based <= 0) return;
    int lineCount = static_cast<int>(SendMessageA(hwnd, EM_GETLINECOUNT, 0, 0));
    if (line1Based > lineCount) return;
    int start = static_cast<int>(SendMessageA(hwnd, EM_LINEINDEX, line1Based - 1, 0));
    if (start < 0) return;
    int len = static_cast<int>(SendMessageA(hwnd, EM_LINELENGTH, start, 0));
    CHARRANGE cr = {start, start + std::max(1, len)};
    SendMessageA(hwnd, EM_EXSETSEL, 0, reinterpret_cast<LPARAM>(&cr));
    CHARFORMAT2A cf = {};
    cf.cbSize = sizeof(cf);
    cf.dwMask = CFM_BACKCOLOR;
    cf.crBackColor = bg;
    SendMessageA(hwnd, EM_SETCHARFORMAT, SCF_SELECTION, reinterpret_cast<LPARAM>(&cf));
}

void getCursorLnCol(int& outLn, int& outCol) {
    outLn = 1; outCol = 1;
    if (!g_hwndEditor) return;
    CHARRANGE cr = {};
    SendMessageA(g_hwndEditor, EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&cr));
    int lineIdx = static_cast<int>(SendMessageA(g_hwndEditor, EM_EXLINEFROMCHAR, 0, cr.cpMin));
    int lineStart = static_cast<int>(SendMessageA(g_hwndEditor, EM_LINEINDEX, lineIdx, 0));
    outLn = lineIdx + 1;
    outCol = std::max(1, static_cast<int>(cr.cpMin - lineStart + 1));
}

void updateCurrentLineHighlight() {
    if (!g_hwndEditor || g_isHighlighting) return;
    int ln = 1, col = 1;
    getCursorLnCol(ln, col);
    if (ln == g_prevCurLine) return;

    g_isHighlighting = true;
    CHARRANGE savedSel = {};
    SendMessageA(g_hwndEditor, EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&savedSel));
    POINT savedScroll = {};
    SendMessageA(g_hwndEditor, EM_GETSCROLLPOS, 0, reinterpret_cast<LPARAM>(&savedScroll));

    SendMessageA(g_hwndEditor, WM_SETREDRAW, FALSE, 0);
    if (g_prevCurLine > 0 && g_prevCurLine != g_errorLine && !(g_artifacts.debugging && g_prevCurLine == g_debugLine)) {
        setRichLineBg(g_hwndEditor, g_prevCurLine, COL_BG_VOID);
    }
    if (ln != g_errorLine && !(g_artifacts.debugging && ln == g_debugLine)) {
        setRichLineBg(g_hwndEditor, ln, COL_BG_CUR_LINE);
    }
    g_prevCurLine = ln;

    SendMessageA(g_hwndEditor, EM_EXSETSEL, 0, reinterpret_cast<LPARAM>(&savedSel));
    SendMessageA(g_hwndEditor, EM_SETSCROLLPOS, 0, reinterpret_cast<LPARAM>(&savedScroll));
    SendMessageA(g_hwndEditor, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(g_hwndEditor, nullptr, FALSE);
    g_isHighlighting = false;

    updateGutter();
}

// ============================================================================
// Hover Subclassing for Smooth Button & ListBox Hover States
// ============================================================================

LRESULT CALLBACK OwnerBtnHoverProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    WNDPROC orig = reinterpret_cast<WNDPROC>(GetWindowLongPtrA(hwnd, GWLP_USERDATA));
    if (msg == WM_MOUSEMOVE) {
        if (g_hoverHwnd != hwnd) {
            HWND prev = g_hoverHwnd;
            g_hoverHwnd = hwnd;
            if (prev) InvalidateRect(prev, nullptr, FALSE);
            InvalidateRect(hwnd, nullptr, FALSE);
            TRACKMOUSEEVENT tme = {sizeof(tme), TME_LEAVE, hwnd, 0};
            TrackMouseEvent(&tme);
        }
        // Check editor tab close button hit on click/hover
    } else if (msg == WM_MOUSELEAVE) {
        if (g_hoverHwnd == hwnd) {
            g_hoverHwnd = nullptr;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
    } else if (msg == WM_LBUTTONUP) {
        int id = static_cast<int>(GetDlgCtrlID(hwnd));
        if (id >= ID_ED_TAB_BASE && id < ID_ED_TAB_BASE + 8 && g_tabs.size() > 1) {
            POINT pt = {static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam))};
            RECT rc; GetClientRect(hwnd, &rc);
            if (pt.x >= rc.right - S(22) && pt.x <= rc.right) {
                closeTabAt(id - ID_ED_TAB_BASE);
                return 0;
            }
        }
    }
    return CallWindowProcA(orig, hwnd, msg, wParam, lParam);
}

void attachHoverProc(HWND hwnd) {
    LONG_PTR prev = SetWindowLongPtrA(hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(OwnerBtnHoverProc));
    SetWindowLongPtrA(hwnd, GWLP_USERDATA, prev);
}

LRESULT CALLBACK SideListHoverProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_MOUSEMOVE) {
        POINT pt = {static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam))};
        LRESULT item = SendMessageA(hwnd, LB_ITEMFROMPOINT, 0, MAKELPARAM(pt.x, pt.y));
        int idx = (HIWORD(item) == 0) ? static_cast<int>(LOWORD(item)) : -1;
        if (idx != g_hoverSideIdx) {
            g_hoverSideIdx = idx;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        TRACKMOUSEEVENT tme = {sizeof(tme), TME_LEAVE, hwnd, 0};
        TrackMouseEvent(&tme);
    } else if (msg == WM_MOUSELEAVE) {
        if (g_hoverSideIdx != -1) {
            g_hoverSideIdx = -1;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
    }
    return CallWindowProcA(g_origListProc, hwnd, msg, wParam, lParam);
}

LRESULT CALLBACK StdinPlaceholderProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    LRESULT res = CallWindowProcA(g_origStdinProc, hwnd, msg, wParam, lParam);
    if (msg == WM_PAINT && GetWindowTextLengthA(hwnd) == 0 && GetFocus() != hwnd) {
        HDC hdc = GetDC(hwnd);
        if (hdc) {
            RECT rc; GetClientRect(hwnd, &rc);
            FillRect(hdc, &rc, g_brSurface);
            SetBkMode(hdc, TRANSPARENT);
            SetTextColor(hdc, COL_TEXT_DIM);
            HFONT oldF = reinterpret_cast<HFONT>(SelectObject(hdc, g_fontUi));
            RECT tr = {rc.left + S(2), rc.top, rc.right - S(4), rc.bottom};
            DrawTextA(hdc, "Program input (optional)...", -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            SelectObject(hdc, oldF);
            ReleaseDC(hwnd, hdc);
        }
    } else if (msg == WM_SETFOCUS || msg == WM_KILLFOCUS) {
        InvalidateRect(hwnd, nullptr, FALSE);
    }
    return res;
}

// ============================================================================
// Gutter, CFG Graph, Sidebar, Syntax Highlighting
// ============================================================================

void updateGutter() {
    if (g_hwndGutter) InvalidateRect(g_hwndGutter, nullptr, FALSE);
}

void drawOwnerGutter(HDC hdc, const RECT& rc) {
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    HDC memDc = CreateCompatibleDC(hdc);
    HBITMAP memBmp = CreateCompatibleBitmap(hdc, w, h);
    HBITMAP oldBmp = reinterpret_cast<HBITMAP>(SelectObject(memDc, memBmp));

    RECT lrc = {0, 0, w, h};
    FillRect(memDc, &lrc, g_brVoid);

    Gdiplus::Graphics g(memDc);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);

    Gdiplus::Pen bpen(gpCol(COL_BORDER), 1.0f);
    g.DrawLine(&bpen, w - 1, 0, w - 1, h);

    if (g_hwndEditor) {
        int firstLine = static_cast<int>(SendMessageA(g_hwndEditor, EM_GETFIRSTVISIBLELINE, 0, 0));
        int lineCount = static_cast<int>(SendMessageA(g_hwndEditor, EM_GETLINECOUNT, 0, 0));
        if (lineCount < 1) lineCount = 1;

        HFONT oldFont = reinterpret_cast<HFONT>(SelectObject(memDc, g_fontCode));
        TEXTMETRICA tm = {};
        GetTextMetricsA(memDc, &tm);
        int lineH = std::max(16, static_cast<int>(tm.tmHeight));

        int curLn = 1, curCol = 1;
        getCursorLnCol(curLn, curCol);

        const auto& bps = curTab().breakpoints;
        int y = S(2);
        int firstStart = static_cast<int>(SendMessageA(g_hwndEditor, EM_LINEINDEX, firstLine, 0));
        if (firstStart >= 0) {
            POINTL pt = {};
            SendMessageA(g_hwndEditor, EM_POSFROMCHAR, reinterpret_cast<WPARAM>(&pt), firstStart);
            if (pt.y >= -lineH && pt.y <= S(16)) y = pt.y;
        }
        SetBkMode(memDc, TRANSPARENT);
        for (int idx = firstLine; idx < lineCount && y < h; ++idx) {
            int ln = idx + 1;
            bool isBp = bps.count(ln) > 0;
            bool isDbg = g_artifacts.debugging && (ln == g_debugLine);
            bool isErr = (ln == g_errorLine);
            bool isCur = (ln == curLn);

            if (isDbg) {
                Gdiplus::SolidBrush db(gpCol(COL_BG_DBG_LINE));
                g.FillRectangle(&db, 0, y, w - 1, lineH);
            } else if (isErr) {
                Gdiplus::SolidBrush eb(gpCol(COL_BG_ERR_LINE));
                g.FillRectangle(&eb, 0, y, w - 1, lineH);
            } else if (isCur) {
                Gdiplus::SolidBrush cb(gpCol(COL_BG_CUR_LINE));
                g.FillRectangle(&cb, 0, y, w - 1, lineH);
            }

            if (isBp) {
                Gdiplus::SolidBrush rb(gpCol(COL_ERR));
                float cy = y + lineH * 0.5f;
                float r = static_cast<float>(S(4));
                g.FillEllipse(&rb, static_cast<float>(S(8)), cy - r, r * 2.0f, r * 2.0f);
            }

            COLORREF fg = isErr ? COL_ERR : (isDbg ? COL_ACCENT : (isCur ? COL_TEXT_SUB : COL_TEXT_DIM));
            SetTextColor(memDc, fg);
            std::string numStr = std::to_string(ln);
            RECT tr = {S(16), y, w - S(12), y + lineH};
            DrawTextA(memDc, numStr.c_str(), -1, &tr, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
            y += lineH;
        }
        SelectObject(memDc, oldFont);
    }

    BitBlt(hdc, rc.left, rc.top, w, h, memDc, 0, 0, SRCCOPY);
    SelectObject(memDc, oldBmp);
    DeleteObject(memBmp);
    DeleteDC(memDc);
}

void drawCfgGraphPanel(HDC hdc, const RECT& rc) {
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    HDC memDc = CreateCompatibleDC(hdc);
    HBITMAP memBmp = CreateCompatibleBitmap(hdc, w, h);
    HBITMAP oldBmp = reinterpret_cast<HBITMAP>(SelectObject(memDc, memBmp));

    RECT lrc = {0, 0, w, h};
    FillRect(memDc, &lrc, g_brVoid);

    Gdiplus::Graphics g(memDc);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);

    Gdiplus::Pen bpen(gpCol(COL_BORDER), 1.0f);
    g.DrawLine(&bpen, 0, h - 1, w, h - 1);

    if (g_artifacts.cfgGraphs.empty()) {
        SetBkMode(memDc, TRANSPARENT);
        SetTextColor(memDc, COL_TEXT_DIM);
        HFONT oldF = reinterpret_cast<HFONT>(SelectObject(memDc, g_fontSmall));
        RECT tr = {S(12), 0, w, h};
        DrawTextA(memDc, "Build or Run to inspect Control-Flow Graph", -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        SelectObject(memDc, oldF);
    } else {
        const CfgGraphFunc* fn = &g_artifacts.cfgGraphs.back();
        for (const auto& gf : g_artifacts.cfgGraphs) {
            if (gf.name == "main") { fn = &gf; break; }
        }
        const int n = static_cast<int>(fn->blocks.size());
        if (n > 0) {
            int cols = std::min(4, std::max(2, (w - S(24)) / S(140)));
            int colW = S(138);
            int rowH = S(52);

            struct Box { int x, y, bw, bh; };
            std::vector<Box> boxes(static_cast<size_t>(n));
            for (int i = 0; i < n; ++i) {
                boxes[static_cast<size_t>(i)] = Box{S(12) + (i % cols) * colW, S(10) + (i / cols) * rowH, S(120), S(34)};
            }

            auto findBlockIdx = [&](const std::string& lbl) -> int {
                for (int i = 0; i < n; ++i) {
                    if (fn->blocks[static_cast<size_t>(i)].label == lbl) return i;
                }
                return -1;
            };

            for (int i = 0; i < n; ++i) {
                const auto& b = fn->blocks[static_cast<size_t>(i)];
                const auto& srcBox = boxes[static_cast<size_t>(i)];
                auto drawEdge = [&](const std::string& tgt, COLORREF col) {
                    int ti = findBlockIdx(tgt);
                    if (ti < 0) return;
                    const auto& dstBox = boxes[static_cast<size_t>(ti)];
                    Gdiplus::Pen ep(gpCol(col, 200), 1.4f);
                    Gdiplus::REAL x1 = static_cast<Gdiplus::REAL>(srcBox.x + srcBox.bw / 2);
                    Gdiplus::REAL y1 = static_cast<Gdiplus::REAL>(srcBox.y + srcBox.bh);
                    Gdiplus::REAL x2 = static_cast<Gdiplus::REAL>(dstBox.x + dstBox.bw / 2);
                    Gdiplus::REAL y2 = static_cast<Gdiplus::REAL>(dstBox.y);
                    Gdiplus::REAL my = (y1 + y2) * 0.5f;
                    g.DrawBezier(&ep, x1, y1, x1, my, x2, my, x2, y2);
                };
                if (b.termKind == "br") drawEdge(b.target, COL_TEXT_DIM);
                else if (b.termKind == "cbr") {
                    drawEdge(b.trueTarget, COL_OK);
                    drawEdge(b.falseTarget, COL_ERR);
                }
            }

            SetBkMode(memDc, TRANSPARENT);
            HFONT oldF = reinterpret_cast<HFONT>(SelectObject(memDc, g_fontSmall));
            for (int i = 0; i < n; ++i) {
                const auto& b = fn->blocks[static_cast<size_t>(i)];
                const auto& bx = boxes[static_cast<size_t>(i)];
                if (bx.y + bx.bh > h - S(4)) break;
                fillRoundedRect(g, static_cast<Gdiplus::REAL>(bx.x), static_cast<Gdiplus::REAL>(bx.y),
                                static_cast<Gdiplus::REAL>(bx.bw), static_cast<Gdiplus::REAL>(bx.bh),
                                6.0f, gpCol(COL_BG_SURFACE), gpCol(COL_BORDER_STR), 1.0f);
                SetTextColor(memDc, COL_TEXT_MAIN);
                RECT lr = {bx.x + S(8), bx.y + S(3), bx.x + bx.bw - S(6), bx.y + S(18)};
                DrawTextA(memDc, b.label.c_str(), -1, &lr, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS);
                SetTextColor(memDc, COL_TEXT_DIM);
                std::string sub = std::to_string(b.opCount) + " op(s)";
                RECT sr = {bx.x + S(8), bx.y + S(17), bx.x + bx.bw - S(6), bx.y + S(31)};
                DrawTextA(memDc, sub.c_str(), -1, &sr, DT_LEFT | DT_SINGLELINE);
            }
            SelectObject(memDc, oldF);
        }
    }

    BitBlt(hdc, rc.left, rc.top, w, h, memDc, 0, 0, SRCCOPY);
    SelectObject(memDc, oldBmp);
    DeleteObject(memBmp);
    DeleteDC(memDc);
}

void drawSidebarItem(const DRAWITEMSTRUCT* dis) {
    if (dis->itemID == static_cast<UINT>(-1)) return;
    HDC hdc = dis->hDC;
    RECT rc = dis->rcItem;
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    int idx = static_cast<int>(dis->itemID);
    bool selected = (dis->itemState & ODS_SELECTED) != 0;
    bool hovered = (idx == g_hoverSideIdx);

    bool isActiveExample = false;
    if (idx < static_cast<int>(g_sideActions.size()) && g_sideActions[static_cast<size_t>(idx)].exampleIdx >= 0) {
        int exIdx = g_sideActions[static_cast<size_t>(idx)].exampleIdx;
        if (curTab().title == BUILTIN_EXAMPLES[exIdx].filename) isActiveExample = true;
    }

    HDC memDc = CreateCompatibleDC(hdc);
    HBITMAP memBmp = CreateCompatibleBitmap(hdc, w, h);
    HBITMAP oldBmp = reinterpret_cast<HBITMAP>(SelectObject(memDc, memBmp));

    RECT lrc = {0, 0, w, h};
    FillRect(memDc, &lrc, g_brBase);

    Gdiplus::Graphics g(memDc);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);

    if (selected || isActiveExample || hovered) {
        COLORREF pillCol = (selected || isActiveExample) ? COL_BG_PILL : RGB(22, 22, 28);
        COLORREF brdCol = isActiveExample ? COL_BORDER_STR : pillCol;
        fillRoundedRect(g, static_cast<Gdiplus::REAL>(S(6)), 1.0f,
                        static_cast<Gdiplus::REAL>(w - S(12)), static_cast<Gdiplus::REAL>(h - 2),
                        6.0f, gpCol(pillCol), gpCol(brdCol), 1.0f);
    }

    // Crisp vector file / symbol icon
    int iconX = S(14);
    int cy = h / 2;
    if (g_sideView == 0) {
        Gdiplus::Pen fpen(gpCol(isActiveExample ? COL_ACCENT : COL_SYN_KW), 1.3f);
        float ix = static_cast<float>(iconX);
        float iy = static_cast<float>(cy - S(6));
        float iw = static_cast<float>(S(10));
        float ih = static_cast<float>(S(12));
        Gdiplus::PointF pts[5] = {{ix, iy}, {ix + iw * 0.65f, iy}, {ix + iw, iy + ih * 0.3f}, {ix + iw, iy + ih}, {ix, iy + ih}};
        g.DrawPolygon(&fpen, pts, 5);
    } else if (g_sideView == 1) {
        Gdiplus::SolidBrush sbr(gpCol(COL_SYN_CTRL));
        float r = static_cast<float>(S(3));
        g.FillEllipse(&sbr, static_cast<float>(iconX + S(2)), cy - r, r * 2.0f, r * 2.0f);
    } else {
        Gdiplus::Pen spen(gpCol(COL_SYN_TYPE), 1.3f);
        g.DrawLine(&spen, iconX + S(1), cy, iconX + S(9), cy);
        g.DrawLine(&spen, iconX + S(5), cy - S(4), iconX + S(5), cy + S(4));
    }

    char txt[256] = {0};
    SendMessageA(dis->hwndItem, LB_GETTEXT, dis->itemID, reinterpret_cast<LPARAM>(txt));
    SetBkMode(memDc, TRANSPARENT);
    SetTextColor(memDc, (isActiveExample || selected || hovered) ? COL_TEXT_MAIN : COL_TEXT_SUB);
    HFONT oldFont = reinterpret_cast<HFONT>(SelectObject(memDc, g_fontUi));
    RECT tr = {S(30), 0, w - S(10), h};
    DrawTextA(memDc, txt, -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    SelectObject(memDc, oldFont);

    BitBlt(hdc, rc.left, rc.top, w, h, memDc, 0, 0, SRCCOPY);
    SelectObject(memDc, oldBmp);
    DeleteObject(memBmp);
    DeleteDC(memDc);
}

void refreshSidebarList() {
    if (!g_hwndSideList) return;
    SendMessageA(g_hwndSideList, LB_RESETCONTENT, 0, 0);
    g_sideActions.clear();

    if (g_sideView == 0) {
        SetWindowTextA(g_lblSideHdr, "  WORKSPACE");
        SetWindowTextA(g_lblSideSub1, "  EXAMPLES");
        SetWindowTextA(g_lblSideSub2, "  QUICK SNIPPETS");
        ShowWindow(g_btnNewTab, SW_SHOW);
        ShowWindow(g_lblSideSub2, SW_SHOW);
        for (int i = 0; i < 6; ++i) ShowWindow(g_chipBtns[i], SW_SHOW);

        for (size_t i = 0; i < sizeof(BUILTIN_EXAMPLES) / sizeof(BUILTIN_EXAMPLES[0]); ++i) {
            SendMessageA(g_hwndSideList, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(BUILTIN_EXAMPLES[i].title));
            g_sideActions.push_back(SideItemAction{static_cast<int>(i), 0, -1});
        }
    } else if (g_sideView == 1) {
        SetWindowTextA(g_lblSideHdr, "  OUTLINE");
        SetWindowTextA(g_lblSideSub1, "  CLASSES & FUNCTIONS");
        ShowWindow(g_btnNewTab, SW_HIDE);
        ShowWindow(g_lblSideSub2, SW_HIDE);
        for (int i = 0; i < 6; ++i) ShowWindow(g_chipBtns[i], SW_HIDE);

        std::string source = stripCr(getWinText(g_hwndEditor));
        std::istringstream iss(source);
        std::string line;
        int lineNum = 0;
        int braceDepth = 0;
        int classDepth = -1;
        while (std::getline(iss, line)) {
            lineNum++;
            size_t first = line.find_first_not_of(" \t");
            if (first == std::string::npos) continue;
            std::string trimmed = line.substr(first);
            if (trimmed.rfind("class ", 0) == 0) {
                size_t endName = trimmed.find_first_of(" :{", 6);
                std::string clsName = (endName == std::string::npos) ? trimmed.substr(6) : trimmed.substr(6, endName - 6);
                std::string row = "class " + clsName + "  :" + std::to_string(lineNum);
                SendMessageA(g_hwndSideList, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(row.c_str()));
                g_sideActions.push_back(SideItemAction{-1, lineNum, -1});
                classDepth = braceDepth;
            } else if (trimmed.find('(') != std::string::npos &&
                       trimmed.find(';') == std::string::npos &&
                       trimmed.rfind("if", 0) != 0 &&
                       trimmed.rfind("while", 0) != 0 &&
                       trimmed.rfind("for", 0) != 0 &&
                       trimmed.rfind("switch", 0) != 0) {
                size_t paren = trimmed.find('(');
                std::string sig = trimmed.substr(0, paren) + "()";
                std::string prefix = (classDepth >= 0 && braceDepth > classDepth) ? "  " : "";
                std::string row = prefix + sig + "  :" + std::to_string(lineNum);
                SendMessageA(g_hwndSideList, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(row.c_str()));
                g_sideActions.push_back(SideItemAction{-1, lineNum, -1});
            }
            for (char c : line) {
                if (c == '{') braceDepth++;
                else if (c == '}') {
                    braceDepth--;
                    if (classDepth >= 0 && braceDepth <= classDepth) classDepth = -1;
                }
            }
        }
        if (g_sideActions.empty()) {
            SendMessageA(g_hwndSideList, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>("(No classes or functions)"));
            g_sideActions.push_back(SideItemAction{-1, 0, -1});
        }
    } else {
        SetWindowTextA(g_lblSideHdr, "  SNIPPETS & MACROS");
        SetWindowTextA(g_lblSideSub1, "  INSERT SNIPPET / MACROS");
        ShowWindow(g_btnNewTab, SW_HIDE);
        ShowWindow(g_lblSideSub2, SW_HIDE);
        for (int i = 0; i < 6; ++i) ShowWindow(g_chipBtns[i], SW_HIDE);

        if (!g_artifacts.macrosText.empty()) {
            std::istringstream miss(g_artifacts.macrosText);
            std::string mline;
            while (std::getline(miss, mline)) {
                if (mline.empty()) continue;
                SendMessageA(g_hwndSideList, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(mline.c_str()));
                g_sideActions.push_back(SideItemAction{-1, 0, -1});
            }
        }
        for (size_t i = 0; i < sizeof(SNIPPETS) / sizeof(SNIPPETS[0]); ++i) {
            std::string row = std::string(SNIPPETS[i].label) + "  [" + SNIPPETS[i].tag + "]";
            SendMessageA(g_hwndSideList, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(row.c_str()));
            g_sideActions.push_back(SideItemAction{-1, 0, static_cast<int>(i)});
        }
    }

    RECT rc;
    GetClientRect(g_hwndMain, &rc);
    layoutControls(rc.right - rc.left, rc.bottom - rc.top);
}

void applySyntaxHighlighting() {
    if (!g_hwndEditor || g_isHighlighting) return;
    g_isHighlighting = true;

    std::string text = stripCr(getWinText(g_hwndEditor));

    CHARRANGE savedSel = {};
    SendMessageA(g_hwndEditor, EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&savedSel));
    POINT savedScroll = {};
    SendMessageA(g_hwndEditor, EM_GETSCROLLPOS, 0, reinterpret_cast<LPARAM>(&savedScroll));

    SendMessageA(g_hwndEditor, WM_SETREDRAW, FALSE, 0);

    setRichRangeColor(g_hwndEditor, 0, static_cast<int>(text.size()), COL_TEXT_MAIN, COL_BG_VOID, false, false);

    static const std::unordered_set<std::string> typeWords = {
        "int", "double", "float", "bool", "void", "string", "class", "struct",
        "auto", "constexpr", "consteval", "concept", "template", "typename",
        "vector", "array", "pair", "optional", "variant", "any", "span", "string_view",
        "atomic", "thread", "source_location"
    };
    static const std::unordered_set<std::string> kwWords = {
        "public", "private", "using", "namespace", "this", "true", "false",
        "requires", "noexcept", "static_assert", "default"
    };
    static const std::unordered_set<std::string> ctrlWords = {
        "if", "else", "while", "do", "for", "switch", "case",
        "break", "continue", "return", "cout", "cin", "endl", "print"
    };

    size_t i = 0;
    const size_t n = text.size();
    while (i < n) {
        char c = text[i];

        if (c == '#') {
            size_t start = i;
            while (i < n && text[i] != '\n') ++i;
            setRichRangeColor(g_hwndEditor, static_cast<int>(start), static_cast<int>(i), COL_SYN_PRE);
            continue;
        }
        if (c == '/' && i + 1 < n && text[i + 1] == '/') {
            size_t start = i;
            while (i < n && text[i] != '\n') ++i;
            setRichRangeColor(g_hwndEditor, static_cast<int>(start), static_cast<int>(i), COL_SYN_COM, COL_BG_VOID, false, true);
            continue;
        }
        if (c == '/' && i + 1 < n && text[i + 1] == '*') {
            size_t start = i;
            i += 2;
            while (i + 1 < n && !(text[i] == '*' && text[i + 1] == '/')) ++i;
            if (i + 1 < n) i += 2;
            else i = n;
            setRichRangeColor(g_hwndEditor, static_cast<int>(start), static_cast<int>(i), COL_SYN_COM, COL_BG_VOID, false, true);
            continue;
        }
        if (c == '"' || c == '\'') {
            char q = c;
            size_t start = i++;
            while (i < n && text[i] != q && text[i] != '\n') {
                if (text[i] == '\\' && i + 1 < n) i += 2;
                else ++i;
            }
            if (i < n && text[i] == q) ++i;
            setRichRangeColor(g_hwndEditor, static_cast<int>(start), static_cast<int>(i), COL_SYN_STR);
            continue;
        }
        if (std::isdigit(static_cast<unsigned char>(c))) {
            size_t start = i;
            while (i < n && (std::isdigit(static_cast<unsigned char>(text[i])) || text[i] == '.')) ++i;
            setRichRangeColor(g_hwndEditor, static_cast<int>(start), static_cast<int>(i), COL_SYN_NUM);
            continue;
        }
        if (std::isalpha(static_cast<unsigned char>(c)) || c == '_') {
            size_t start = i;
            while (i < n && (std::isalnum(static_cast<unsigned char>(text[i])) || text[i] == '_')) ++i;
            std::string word = text.substr(start, i - start);
            if (typeWords.count(word)) {
                setRichRangeColor(g_hwndEditor, static_cast<int>(start), static_cast<int>(i), COL_SYN_TYPE, COL_BG_VOID, false);
            } else if (kwWords.count(word)) {
                setRichRangeColor(g_hwndEditor, static_cast<int>(start), static_cast<int>(i), COL_SYN_KW, COL_BG_VOID, false);
            } else if (ctrlWords.count(word)) {
                setRichRangeColor(g_hwndEditor, static_cast<int>(start), static_cast<int>(i), COL_SYN_CTRL, COL_BG_VOID, false);
            }
            continue;
        }
        ++i;
    }

    int curLn = 1, curCol = 1;
    // Restore selection briefly to read cursor line
    SendMessageA(g_hwndEditor, EM_EXSETSEL, 0, reinterpret_cast<LPARAM>(&savedSel));
    getCursorLnCol(curLn, curCol);
    g_prevCurLine = curLn;
    if (curLn != g_errorLine && !(g_artifacts.debugging && curLn == g_debugLine)) {
        setRichLineBg(g_hwndEditor, curLn, COL_BG_CUR_LINE);
    }

    if (g_errorLine > 0) {
        setRichLineBg(g_hwndEditor, g_errorLine, COL_BG_ERR_LINE);
    }
    if (g_artifacts.debugging && g_debugLine > 0) {
        setRichLineBg(g_hwndEditor, g_debugLine, COL_BG_DBG_LINE);
    }

    SendMessageA(g_hwndEditor, EM_EXSETSEL, 0, reinterpret_cast<LPARAM>(&savedSel));
    SendMessageA(g_hwndEditor, EM_SETSCROLLPOS, 0, reinterpret_cast<LPARAM>(&savedScroll));
    SendMessageA(g_hwndEditor, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(g_hwndEditor, nullptr, TRUE);

    updateGutter();
    refreshSidebarList();
    g_isHighlighting = false;
}

void setOutputColored(const std::string& text, bool isError, bool isWarning = false) {
    std::string displayText = text;
    if (g_activeInspTab == 0 && g_artifacts.compiledOk && !isError && !isWarning) {
        size_t pos = displayText.rfind("\n[Process exited with status");
        if (pos == std::string::npos && displayText.rfind("[Process exited with status", 0) == 0) pos = 0;
        if (pos != std::string::npos) {
            displayText = displayText.substr(0, pos);
            while (!displayText.empty() && (displayText.back() == '\n' || displayText.back() == '\r')) {
                displayText.pop_back();
            }
        }
    }
    std::string plain = stripCr(displayText);
    std::string winOut = normalizeCrLf(displayText);
    SetWindowTextA(g_hwndOutput, winOut.c_str());

    COLORREF fg = isError ? COL_ERR_OUT : (isWarning ? COL_WARN : COL_TEXT_MAIN);
    setRichRangeColor(g_hwndOutput, 0, static_cast<int>(plain.size()), fg, COL_BG_VOID);
    if (!isError && !isWarning) {
        size_t pos = plain.find("[Process exited with status");
        if (pos == std::string::npos) pos = plain.find("[Build succeeded");
        if (pos == std::string::npos) pos = plain.find("[Native C++23 Build succeeded");
        if (pos != std::string::npos) {
            setRichRangeColor(g_hwndOutput, static_cast<int>(pos), static_cast<int>(plain.size()),
                              COL_OK, COL_BG_VOID, true);
        }
    }
    CHARRANGE endCr = {0, 0};
    SendMessageA(g_hwndOutput, EM_EXSETSEL, 0, reinterpret_cast<LPARAM>(&endCr));
}

void refreshAllChrome() {
    std::string probLbl = "Problems (" + std::to_string(g_artifacts.errCount + g_artifacts.warnCount) + ")";
    if (g_inspTabBtns[1]) SetWindowTextA(g_inspTabBtns[1], probLbl.c_str());

    bool dbg = g_artifacts.debugging;
    if (g_btnStep) ShowWindow(g_btnStep, dbg ? SW_SHOW : SW_HIDE);
    if (g_btnCont) ShowWindow(g_btnCont, dbg ? SW_SHOW : SW_HIDE);
    if (g_btnStop) ShowWindow(g_btnStop, dbg ? SW_SHOW : SW_HIDE);

    for (size_t i = 0; i < 8; ++i) {
        if (!g_edTabBtns[i]) continue;
        if (i < g_tabs.size()) {
            std::string tabTitle = g_tabs[i].title + (g_tabs[i].dirty ? "*" : "");
            SetWindowTextA(g_edTabBtns[i], tabTitle.c_str());
            ShowWindow(g_edTabBtns[i], SW_SHOW);
        } else {
            ShowWindow(g_edTabBtns[i], SW_HIDE);
        }
    }

    const char* paneTitles[8] = {
        "  Terminal Output", "  Diagnostics & Warnings", "  Control-Flow Graph & Basic-Block IR",
        "  Intel x86-64 Assembly", "  Abstract Syntax Tree", "  Symbol Table & Preprocessor",
        "  -O2 Optimization Passes", "  Debugger & Execution Profiler"
    };
    if (g_lblPaneBar) SetWindowTextA(g_lblPaneBar, paneTitles[g_activeInspTab]);

    if (g_hwndPipeBar) InvalidateRect(g_hwndPipeBar, nullptr, FALSE);
    if (g_hwndExitBadge) {
        bool showBadge = (g_activeInspTab == 0 && g_artifacts.compiledOk);
        ShowWindow(g_hwndExitBadge, showBadge ? SW_SHOW : SW_HIDE);
        if (showBadge) InvalidateRect(g_hwndExitBadge, nullptr, FALSE);
    }
    if (g_hwndCfgGraph) {
        ShowWindow(g_hwndCfgGraph, (g_activeInspTab == 2) ? SW_SHOW : SW_HIDE);
        InvalidateRect(g_hwndCfgGraph, nullptr, FALSE);
    }
    if (g_hwndStatusBar) InvalidateRect(g_hwndStatusBar, nullptr, FALSE);
    if (g_btnOpt) InvalidateRect(g_btnOpt, nullptr, FALSE);
    for (int i = 0; i < 3; ++i) if (g_railBtns[i]) InvalidateRect(g_railBtns[i], nullptr, FALSE);
    for (int i = 0; i < 8; ++i) {
        if (g_edTabBtns[i]) InvalidateRect(g_edTabBtns[i], nullptr, FALSE);
        if (g_inspTabBtns[i]) InvalidateRect(g_inspTabBtns[i], nullptr, FALSE);
    }

    RECT rc;
    if (g_hwndMain && GetClientRect(g_hwndMain, &rc)) {
        layoutControls(rc.right - rc.left, rc.bottom - rc.top);
    }
}

void showActiveInspTab() {
    refreshAllChrome();
    switch (g_activeInspTab) {
        case 0: setOutputColored(g_artifacts.terminalText, g_artifacts.hasError); break;
        case 1: setOutputColored(g_artifacts.problemsText, g_artifacts.errCount > 0,
                                 g_artifacts.errCount == 0 && g_artifacts.warnCount > 0); break;
        case 2: setOutputColored(g_artifacts.cfgIrText, false); break;
        case 3: setOutputColored(g_artifacts.asmText, false); break;
        case 4: setOutputColored(g_artifacts.astText, false); break;
        case 5: setOutputColored(g_artifacts.symbolsText, false); break;
        case 6: setOutputColored(g_artifacts.optText, false); break;
        case 7: setOutputColored(g_artifacts.debugText, false); break;
    }
}

void jumpToEditorLine(int line1Based) {
    if (line1Based <= 0) return;
    int lineStart = static_cast<int>(SendMessageA(g_hwndEditor, EM_LINEINDEX, line1Based - 1, 0));
    if (lineStart >= 0) {
        CHARRANGE cr = {lineStart, lineStart};
        SendMessageA(g_hwndEditor, EM_EXSETSEL, 0, reinterpret_cast<LPARAM>(&cr));
        SendMessageA(g_hwndEditor, EM_SCROLLCARET, 0, 0);
        SetFocus(g_hwndEditor);
    }
}

void insertSnippetIndex(int idx) {
    int count = static_cast<int>(sizeof(SNIPPETS) / sizeof(SNIPPETS[0]));
    if (idx < 0 || idx >= count) return;
    g_errorLine = -1;
    SendMessageA(g_hwndEditor, EM_REPLACESEL, TRUE, reinterpret_cast<LPARAM>(SNIPPETS[idx].code));
    applySyntaxHighlighting();
    SetFocus(g_hwndEditor);
}

void openExampleInTab(int exIdx) {
    int count = static_cast<int>(sizeof(BUILTIN_EXAMPLES) / sizeof(BUILTIN_EXAMPLES[0]));
    if (exIdx < 0 || exIdx >= count) return;
    syncActiveTabFromUi();
    g_session.stopDebug();

    const auto& ex = BUILTIN_EXAMPLES[exIdx];
    std::string exCode = ex.code;
    if (exCode.empty()) {
        char exePath[MAX_PATH] = {0};
        GetModuleFileNameA(nullptr, exePath, MAX_PATH);
        std::string dir(exePath);
        size_t pos = dir.find_last_of("\\/");
        dir = (pos == std::string::npos) ? "." : dir.substr(0, pos);
        std::ifstream f(dir + "\\examples\\" + ex.filename, std::ios::binary);
        if (f) {
            std::ostringstream ss;
            ss << f.rdbuf();
            exCode = normalizeCrLf(ss.str());
        }
    }

    for (size_t i = 0; i < g_tabs.size(); ++i) {
        if (g_tabs[i].title == ex.filename && g_tabs[i].filePath.empty()) {
            g_activeEdTab = static_cast<int>(i);
            loadActiveTabIntoUi();
            g_statusMsg = std::string("Switched to ") + ex.title;
            refreshAllChrome();
            return;
        }
    }
    if (g_tabs.size() < 8) {
        g_tabs.push_back(EditorTab{ex.filename, "", exCode, ex.stdinText, {}, false});
        g_activeEdTab = static_cast<int>(g_tabs.size()) - 1;
    } else {
        if (MessageBoxA(g_hwndMain,
                "Maximum 8 tabs are open. Replace the current active tab?",
                "Tab Limit Reached", MB_YESNO | MB_ICONQUESTION) != IDYES) {
            return;
        }
        curTab() = EditorTab{ex.filename, "", exCode, ex.stdinText, {}, false};
    }
    loadActiveTabIntoUi();
    g_statusMsg = std::string("Loaded ") + ex.title;
    refreshAllChrome();
}

void createNewTab() {
    syncActiveTabFromUi();
    g_session.stopDebug();
    if (g_tabs.size() >= 8) {
        g_statusMsg = "Max 8 tabs open";
        refreshAllChrome();
        return;
    }
    std::string title = "unit" + std::to_string(g_tabs.size() + 1) + ".cpp";
    g_tabs.push_back(EditorTab{title, "", SNIPPETS[0].code, "", {}});
    g_activeEdTab = static_cast<int>(g_tabs.size()) - 1;
    loadActiveTabIntoUi();
    g_statusMsg = "Created " + title;
    refreshAllChrome();
}

void closeTabAt(int idx) {
    if (g_tabs.size() <= 1 || idx < 0 || idx >= static_cast<int>(g_tabs.size())) return;
    g_session.stopDebug();
    g_tabs.erase(g_tabs.begin() + idx);
    if (g_activeEdTab >= static_cast<int>(g_tabs.size())) {
        g_activeEdTab = static_cast<int>(g_tabs.size()) - 1;
    } else if (g_activeEdTab > idx) {
        g_activeEdTab--;
    }
    loadActiveTabIntoUi();
}

void closeCurrentTab() {
    closeTabAt(g_activeEdTab);
}

void doRunOrBuild(bool compileOnly) {
    syncActiveTabFromUi();
    std::string source = stripCr(curTab().code);
    std::string stdinStr = stripCr(curTab().stdinText);

    g_artifacts = g_session.compileAndRun(source, stdinStr, g_optO2, compileOnly);
    g_errorLine = g_artifacts.errorLine;
    g_debugLine = -1;

    if (g_artifacts.hasError) {
        g_activeInspTab = 0;
        g_statusMsg = "Error on line " + std::to_string(std::max(1, g_errorLine));
        showActiveInspTab();
        applySyntaxHighlighting();
        if (g_errorLine > 0) jumpToEditorLine(g_errorLine);
    } else {
        if (!compileOnly) g_activeInspTab = 0;
        g_statusMsg = compileOnly ? "Build succeeded" : "Executed cleanly";
        showActiveInspTab();
        applySyntaxHighlighting();
    }
}

void applyDebugResult() {
    g_errorLine = g_artifacts.errorLine;
    g_debugLine = g_artifacts.debugLine;
    if (g_artifacts.hasError) {
        g_activeInspTab = 0;
        g_statusMsg = "Error on line " + std::to_string(std::max(1, g_errorLine));
    } else if (g_artifacts.debugging) {
        g_activeInspTab = 7;
        g_statusMsg = "Paused at line " + std::to_string(g_debugLine);
        jumpToEditorLine(g_debugLine);
    } else {
        g_activeInspTab = 7;
        g_statusMsg = "Execution finished";
    }
    showActiveInspTab();
    applySyntaxHighlighting();
}

void doDebugStartOrContinue() {
    syncActiveTabFromUi();
    std::string source = stripCr(curTab().code);
    std::string stdinStr = stripCr(curTab().stdinText);
    g_artifacts = g_session.debugStartOrContinue(source, stdinStr, curTab().breakpoints, g_optO2);
    applyDebugResult();
}

void doDebugStep() {
    if (!g_session.isDebugging()) {
        doDebugStartOrContinue();
        return;
    }
    syncActiveTabFromUi();
    g_artifacts = g_session.debugStepLine(stripCr(curTab().code), curTab().breakpoints);
    applyDebugResult();
}

void doStopDebug() {
    g_session.stopDebug();
    g_artifacts.debugging = false;
    g_debugLine = -1;
    g_statusMsg = "Debugger stopped";
    refreshAllChrome();
    applySyntaxHighlighting();
}

void toggleBreakpointAtCursor() {
    int ln = 1, col = 1;
    getCursorLnCol(ln, col);
    auto& bps = curTab().breakpoints;
    if (bps.count(ln)) {
        bps.erase(ln);
        g_statusMsg = "Breakpoint removed at line " + std::to_string(ln);
    } else {
        bps.insert(ln);
        g_statusMsg = "Breakpoint set at line " + std::to_string(ln);
    }
    updateGutter();
    refreshAllChrome();
}

void doOpenFile() {
    char fileBuf[MAX_PATH] = {0};
    OPENFILENAMEA ofn = {};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g_hwndMain;
    ofn.lpstrFilter = "C++ / Mini-C++ Files (*.cpp;*.cc;*.mc;*.h)\0*.cpp;*.cc;*.mc;*.h\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile = fileBuf;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;

    if (GetOpenFileNameA(&ofn)) {
        std::ifstream in(fileBuf, std::ios::binary);
        if (!in) return;
        std::ostringstream ss;
        ss << in.rdbuf();
        syncActiveTabFromUi();
        g_session.stopDebug();
        if (g_tabs.size() < 8) {
            g_tabs.push_back(EditorTab{basenameOf(fileBuf), fileBuf, normalizeCrLf(ss.str()), "", {}, false});
            g_activeEdTab = static_cast<int>(g_tabs.size()) - 1;
        } else {
            if (MessageBoxA(g_hwndMain,
                    "Maximum 8 tabs are open. Replace the current active tab?",
                    "Tab Limit Reached", MB_YESNO | MB_ICONQUESTION) != IDYES) {
                return;
            }
            curTab() = EditorTab{basenameOf(fileBuf), fileBuf, normalizeCrLf(ss.str()), "", {}, false};
        }
        loadActiveTabIntoUi();
        g_statusMsg = "Opened " + basenameOf(fileBuf);
        refreshAllChrome();
    }
}

void doSaveFile() {
    syncActiveTabFromUi();
    if (curTab().filePath.empty()) {
        char fileBuf[MAX_PATH] = "program.cpp";
        OPENFILENAMEA ofn = {};
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner = g_hwndMain;
        ofn.lpstrFilter = "C++ Files (*.cpp)\0*.cpp\0Mini-C++ Files (*.mc)\0*.mc\0All Files (*.*)\0*.*\0";
        ofn.lpstrFile = fileBuf;
        ofn.nMaxFile = MAX_PATH;
        ofn.lpstrDefExt = "cpp";
        ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
        if (!GetSaveFileNameA(&ofn)) return;
        curTab().filePath = fileBuf;
        curTab().title = basenameOf(fileBuf);
    }
    if (saveTextFile(curTab().filePath, stripCr(curTab().code))) {
        curTab().dirty = false;
        g_statusMsg = "Saved " + curTab().title;
        refreshAllChrome();
    }
}

// ============================================================================
// Command Palette (Ctrl+K) & Cheat Sheet (F1)
// ============================================================================

struct PaletteCmd {
    std::string label;
    std::string hint;
    int kind; // 0=action, 1=example, 2=snippet
    int arg;
};
std::vector<PaletteCmd> g_palFiltered;

void buildPaletteList(HWND listHwnd, const std::string& query) {
    SendMessageA(listHwnd, LB_RESETCONTENT, 0, 0);
    g_palFiltered.clear();

    std::vector<PaletteCmd> all = {
        {"Run Program", "F9", 0, ID_BTN_RUN},
        {"Build Only (Compile)", "F7", 0, ID_BTN_BUILD},
        {"Start / Continue Debugger", "F10 / F5", 0, ID_BTN_DEBUG},
        {"Step Line", "F11", 0, ID_BTN_STEP},
        {"Toggle Breakpoint on Current Line", "F8", 0, ID_BTN_BP},
        {"Toggle -O2 Optimization Passes", "-O2", 0, ID_BTN_OPT},
        {"Open C++ Reference & Cheat Sheet", "F1", 0, ID_BTN_CHEATSHEET},
        {"New Editor Tab", "Ctrl+N", 0, ID_BTN_NEW_TAB},
        {"Open Local File...", "Ctrl+O", 0, ID_BTN_OPEN},
        {"Save Active Tab", "Ctrl+S", 0, ID_BTN_SAVE}
    };
    for (size_t i = 0; i < sizeof(BUILTIN_EXAMPLES) / sizeof(BUILTIN_EXAMPLES[0]); ++i) {
        all.push_back({std::string("Example: ") + BUILTIN_EXAMPLES[i].title, BUILTIN_EXAMPLES[i].filename, 1, static_cast<int>(i)});
    }
    for (size_t i = 0; i < sizeof(SNIPPETS) / sizeof(SNIPPETS[0]); ++i) {
        all.push_back({std::string("Insert Snippet: ") + SNIPPETS[i].label, SNIPPETS[i].tag, 2, static_cast<int>(i)});
    }

    std::string lq = query;
    std::transform(lq.begin(), lq.end(), lq.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

    for (const auto& c : all) {
        std::string ll = c.label + " " + c.hint;
        std::transform(ll.begin(), ll.end(), ll.begin(), [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
        if (lq.empty() || ll.find(lq) != std::string::npos) {
            std::string row = " " + c.label + "   [" + c.hint + "]";
            SendMessageA(listHwnd, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(row.c_str()));
            g_palFiltered.push_back(c);
        }
    }
    if (!g_palFiltered.empty()) SendMessageA(listHwnd, LB_SETCURSEL, 0, 0);
}

static HWND g_palInputHwnd = nullptr;
static HWND g_palListHwnd = nullptr;
static WNDPROC g_origPalInputProc = nullptr;

LRESULT CALLBACK PaletteInputSubProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_KEYDOWN) {
        HWND parent = GetParent(hwnd);
        if (wParam == VK_ESCAPE) {
            if (parent) DestroyWindow(parent);
            return 0;
        }
        if (wParam == VK_RETURN) {
            if (parent) SendMessageA(parent, WM_APP + 1, 0, 0);
            return 0;
        }
        if (wParam == VK_DOWN || wParam == VK_UP) {
            if (g_palListHwnd) {
                int count = static_cast<int>(SendMessageA(g_palListHwnd, LB_GETCOUNT, 0, 0));
                int sel = static_cast<int>(SendMessageA(g_palListHwnd, LB_GETCURSEL, 0, 0));
                if (count > 0) {
                    if (wParam == VK_DOWN) sel = (sel + 1 < count) ? (sel + 1) : 0;
                    else sel = (sel > 0) ? (sel - 1) : (count - 1);
                    SendMessageA(g_palListHwnd, LB_SETCURSEL, sel, 0);
                }
            }
            return 0;
        }
    }
    LRESULT res = CallWindowProcA(g_origPalInputProc, hwnd, msg, wParam, lParam);
    if (msg == WM_PAINT && GetWindowTextLengthA(hwnd) == 0) {
        HDC hdc = GetDC(hwnd);
        if (hdc) {
            RECT rc; GetClientRect(hwnd, &rc);
            SetBkMode(hdc, TRANSPARENT);
            SetTextColor(hdc, COL_TEXT_DIM);
            HFONT oldF = reinterpret_cast<HFONT>(SelectObject(hdc, g_fontUi));
            RECT tr = {rc.left + S(4), rc.top, rc.right - S(4), rc.bottom};
            DrawTextA(hdc, "Type a command, example, or snippet...", -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            SelectObject(hdc, oldF);
            ReleaseDC(hwnd, hdc);
        }
    }
    return res;
}

LRESULT CALLBACK PaletteWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    static HWND s_input = nullptr;
    static HWND s_list = nullptr;
    auto executeSel = [&]() {
        int sel = static_cast<int>(SendMessageA(s_list, LB_GETCURSEL, 0, 0));
        if (sel >= 0 && sel < static_cast<int>(g_palFiltered.size())) {
            PaletteCmd cmd = g_palFiltered[static_cast<size_t>(sel)];
            DestroyWindow(hwnd);
            if (cmd.kind == 0) SendMessageA(g_hwndMain, WM_COMMAND, MAKEWPARAM(cmd.arg, BN_CLICKED), 0);
            else if (cmd.kind == 1) openExampleInTab(cmd.arg);
            else if (cmd.kind == 2) insertSnippetIndex(cmd.arg);
        }
    };
    switch (msg) {
        case WM_CREATE: {
            s_input = CreateWindowExA(0, "EDIT", "",
                WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
                S(10), S(10), S(480), S(26), hwnd, reinterpret_cast<HMENU>(1), nullptr, nullptr);
            SendMessageA(s_input, WM_SETFONT, reinterpret_cast<WPARAM>(g_fontUi), TRUE);
            g_origPalInputProc = reinterpret_cast<WNDPROC>(
                SetWindowLongPtrA(s_input, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(PaletteInputSubProc)));
            s_list = CreateWindowExA(0, "LISTBOX", "",
                WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT,
                S(10), S(44), S(480), S(240), hwnd, reinterpret_cast<HMENU>(2), nullptr, nullptr);
            SendMessageA(s_list, WM_SETFONT, reinterpret_cast<WPARAM>(g_fontUi), TRUE);
            g_palInputHwnd = s_input;
            g_palListHwnd = s_list;
            if (HMODULE hUx = LoadLibraryA("uxtheme.dll")) {
                typedef HRESULT (WINAPI *PFN_Theme)(HWND, LPCWSTR, LPCWSTR);
                auto pfn = reinterpret_cast<PFN_Theme>(GetProcAddress(hUx, "SetWindowTheme"));
                if (pfn) pfn(s_list, L"DarkMode_Explorer", nullptr);
            }
            buildPaletteList(s_list, "");
            SetFocus(s_input);
            return 0;
        }
        case WM_APP + 1:
            executeSel();
            return 0;
        case WM_CTLCOLOREDIT:
        case WM_CTLCOLORLISTBOX: {
            HDC hdc = reinterpret_cast<HDC>(wParam);
            SetTextColor(hdc, COL_TEXT_MAIN);
            SetBkColor(hdc, COL_BG_VOID);
            return reinterpret_cast<LRESULT>(g_brVoid);
        }
        case WM_COMMAND:
            if (LOWORD(wParam) == 1 && HIWORD(wParam) == EN_CHANGE) {
                buildPaletteList(s_list, getWinText(s_input));
                InvalidateRect(s_input, nullptr, FALSE);
            } else if (LOWORD(wParam) == 2 && HIWORD(wParam) == LBN_DBLCLK) {
                executeSel();
            }
            return 0;
        case WM_KEYDOWN:
            if (wParam == VK_ESCAPE) { DestroyWindow(hwnd); return 0; }
            if (wParam == VK_RETURN) { executeSel(); return 0; }
            break;
        case WM_ACTIVATE:
            if (LOWORD(wParam) == WA_INACTIVE) DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            g_hwndPaletteWin = nullptr;
            g_palInputHwnd = nullptr;
            g_palListHwnd = nullptr;
            g_origPalInputProc = nullptr;
            s_input = nullptr;
            s_list = nullptr;
            return 0;
    }
    return DefWindowProcA(hwnd, msg, wParam, lParam);
}

void showCommandPalette() {
    if (g_hwndPaletteWin && IsWindow(g_hwndPaletteWin)) {
        SetForegroundWindow(g_hwndPaletteWin);
        return;
    }
    static bool reg = false;
    if (!reg) {
        WNDCLASSA wc = {};
        wc.lpfnWndProc = PaletteWndProc;
        wc.hInstance = GetModuleHandleA(nullptr);
        wc.lpszClassName = "ZainPaletteClass";
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        wc.hbrBackground = g_brBase;
        RegisterClassA(&wc);
        reg = true;
    }
    RECT rc;
    GetWindowRect(g_hwndMain, &rc);
    int pw = S(500), ph = S(296);
    int x = rc.left + ((rc.right - rc.left) - pw) / 2;
    int y = rc.top + S(70);
    g_hwndPaletteWin = CreateWindowExA(
        WS_EX_TOOLWINDOW, "ZainPaletteClass", "Command Palette",
        WS_POPUP | WS_BORDER | WS_VISIBLE,
        x, y, pw, ph, g_hwndMain, nullptr, GetModuleHandleA(nullptr), nullptr);
}

struct CheatCardDef {
    int cat; // 1=I/O, 2=Types/Ctrl, 3=OOP, 4=C++20/23, 5=Shortcuts
    const char* badge;
    COLORREF badgeCol;
    const char* title;
    const char* body;
    const char* insertCode; // nullptr for non-insertable shortcut cards
};

static const CheatCardDef CHEAT_CARDS[] = {
    {1, "I/O", RGB(59, 130, 246), "Preprocessor & Headers",
        "#include <iostream>\n"
        "#define TAX_RATE 0.15\n"
        "using namespace std;",
        "#include <iostream>\r\n#define TAX_RATE 0.15\r\nusing namespace std;\r\n"},
    {1, "I/O", RGB(59, 130, 246), "Console Input & Output",
        "int x;\n"
        "cin >> x;  // Reads STDIN strip\n"
        "cout << \"Val: \" << x << endl;\n"
        "print(x);",
        "int x;\r\ncin >> x;\r\ncout << \"Val: \" << x << endl;\r\n"},
    {2, "CORE", RGB(34, 197, 94), "Core Types & Strings",
        "int n = 10;\n"
        "double r = 3.14;\n"
        "bool ok = true;\n"
        "string s = \"Hi\"; // +, .length()",
        "int n = 10;\r\ndouble r = 3.14;\r\nbool ok = true;\r\nstring s = \"Hi\";\r\n"},
    {2, "CORE", RGB(34, 197, 94), "Typed Arrays & Loops",
        "int arr[] = {1, 2, 3};\n"
        "for (int i = 0; i < arr.size(); i++) {\n"
        "    cout << arr[i] << endl;\n"
        "}",
        "int arr[] = {1, 2, 3};\r\nfor (int i = 0; i < arr.size(); i++) {\r\n    cout << arr[i] << endl;\r\n}\r\n"},
    {2, "CTRL", RGB(196, 181, 253), "Switch & Ternary Operator",
        "int b = (x > 0) ? 1 : 0;\n"
        "switch (x) {\n"
        "    case 1: cout << \"One\"; break;\n"
        "    default: cout << \"Other\"; break;\n"
        "}",
        "int b = (x > 0) ? 1 : 0;\r\nswitch (x) {\r\n    case 1: cout << \"One\"; break;\r\n    default: cout << \"Other\"; break;\r\n}\r\n"},
    {2, "FN", RGB(196, 181, 253), "Functions w/ Default Args",
        "double applyTax(double v, double r = 0.15) {\n"
        "    return v + v * r;\n"
        "}",
        "double applyTax(double v, double r = 0.15) {\r\n    return v + v * r;\r\n}\r\n"},
    {3, "OOP", RGB(234, 179, 8), "Class, Access & this->",
        "class Item {\n"
        "private: int val;\n"
        "public:\n"
        "    Item(int v) { this->val = v; }\n"
        "    int get() { return val; }\n"
        "};",
        "class Item {\r\nprivate:\r\n    int val;\r\npublic:\r\n    Item(int v) { this->val = v; }\r\n    int get() { return val; }\r\n};\r\n"},
    {3, "OOP", RGB(234, 179, 8), "Inheritance & Method Override",
        "class Base {\n"
        "public: int show() { return 1; }\n"
        "};\n"
        "class Sub : public Base {\n"
        "public: int show() { return 2; }\n"
        "};",
        "class Base {\r\npublic:\r\n    int show() { return 1; }\r\n};\r\nclass Sub : public Base {\r\npublic:\r\n    int show() { return 2; }\r\n};\r\n"},
    {4, "C++23", RGB(56, 189, 248), "Concepts & Consteval",
        "template<typename T>\n"
        "concept Num = is_arithmetic_v<T>;\n"
        "consteval int sq(int n) { return n * n; }",
        "template<typename T>\r\nconcept Num = is_arithmetic_v<T>;\r\nconsteval int sq(int n) { return n * n; }\r\n"},
    {4, "C++23", RGB(56, 189, 248), "Ranges, Span & Concurrency",
        "auto v = views::iota(1, 6)\n"
        "  | views::transform([](int x){ return x*x; });\n"
        "// Also: span, bit_width, thread, expected",
        nullptr},
    {5, "KEYS", RGB(161, 161, 170), "Compiler & Debugger Keys",
        "F9       Run Program\n"
        "F7       Compile / Build Only\n"
        "F10 / F5 Start or Continue Debug\n"
        "F11 / F8 Step Line / Breakpoint",
        nullptr},
    {5, "KEYS", RGB(161, 161, 170), "Workspace & Navigation",
        "Ctrl+K   Open Command Palette\n"
        "Ctrl+N   New Editor Tab\n"
        "Ctrl+O   Open File    Ctrl+S  Save\n"
        "Ctrl+W   Close Tab    F1      Cheat Sheet",
        nullptr}
};

LRESULT CALLBACK CheatWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    static int s_cat = 0; // 0=All, 1..5
    static int s_scrollY = 0;
    static int s_maxScroll = 0;
    static int s_hoverCard = -1;
    static int s_hoverCat = -1;
    static RECT s_catRects[6] = {};
    static std::vector<std::pair<int, RECT>> s_cardRects;
    static std::string s_toast;
    static int s_bodyTop = 102;

    auto computeLayout = [&](int w, int h) {
        s_cardRects.clear();
        int tx = S(20);
        int ty = S(64);
        const char* catNames[6] = {"All", "I/O & Preproc", "Types & Loops", "OOP & Classes", "C++20/23", "Shortcuts"};
        HDC tmpDc = GetDC(hwnd);
        HFONT oldF = reinterpret_cast<HFONT>(SelectObject(tmpDc, g_fontSmall));
        for (int i = 0; i < 6; ++i) {
            RECT tr = {0, 0, 200, S(26)};
            DrawTextA(tmpDc, catNames[i], -1, &tr, DT_LEFT | DT_SINGLELINE | DT_CALCRECT | DT_NOPREFIX);
            int bw = (tr.right - tr.left) + S(22);
            if (i > 0 && tx + bw > w - S(20)) {
                tx = S(20);
                ty += S(32);
            }
            s_catRects[i] = {tx, ty, tx + bw, ty + S(26)};
            tx += bw + S(8);
        }
        SelectObject(tmpDc, oldF);
        ReleaseDC(hwnd, tmpDc);

        s_bodyTop = ty + S(38);
        int padX = S(20);
        int gapX = S(14);
        int gapY = S(12);
        int areaW = std::max(S(320), w - padX * 2 - S(10));
        int cols = (areaW >= S(580)) ? 2 : 1;
        int cardW = (cols == 2) ? (areaW - gapX) / 2 : areaW;
        int curY = s_bodyTop + S(6) - s_scrollY;

        std::vector<int> visibleIdx;
        int totalCards = static_cast<int>(sizeof(CHEAT_CARDS) / sizeof(CHEAT_CARDS[0]));
        for (int i = 0; i < totalCards; ++i) {
            if (s_cat == 0 || CHEAT_CARDS[i].cat == s_cat) visibleIdx.push_back(i);
        }

        int lineH = S(17);
        for (size_t k = 0; k < visibleIdx.size(); k += static_cast<size_t>(cols)) {
            int rowH = S(116);
            for (int c = 0; c < cols && k + static_cast<size_t>(c) < visibleIdx.size(); ++c) {
                int ci = visibleIdx[k + static_cast<size_t>(c)];
                int lines = 1;
                for (const char* p = CHEAT_CARDS[ci].body; *p; ++p) if (*p == '\n') ++lines;
                int ch = S(58) + lines * lineH + S(20);
                if (ch > rowH) rowH = ch;
            }
            for (int c = 0; c < cols && k + static_cast<size_t>(c) < visibleIdx.size(); ++c) {
                int ci = visibleIdx[k + static_cast<size_t>(c)];
                int cx = padX + c * (cardW + gapX);
                s_cardRects.push_back(std::make_pair(ci, RECT{cx, curY, cx + cardW, curY + rowH}));
            }
            curY += rowH + gapY;
        }
        int contentBottom = curY + s_scrollY;
        s_maxScroll = std::max(0, contentBottom - h + S(12));
        if (s_scrollY > s_maxScroll) {
            int diff = s_scrollY - s_maxScroll;
            s_scrollY = s_maxScroll;
            for (auto& pr : s_cardRects) OffsetRect(&pr.second, 0, diff);
        }
    };

    switch (msg) {
        case WM_CREATE: {
            s_cat = 0;
            s_scrollY = 0;
            s_hoverCard = -1;
            s_hoverCat = -1;
            s_toast.clear();
            if (HMODULE hDwm = LoadLibraryA("dwmapi.dll")) {
                typedef HRESULT (WINAPI *PFN_DwmSet)(HWND, DWORD, LPCVOID, DWORD);
                auto pfn = reinterpret_cast<PFN_DwmSet>(GetProcAddress(hDwm, "DwmSetWindowAttribute"));
                if (pfn) {
                    BOOL dark = TRUE;
                    pfn(hwnd, 20, &dark, sizeof(dark));
                    COLORREF capCol = COL_BG_BASE;
                    pfn(hwnd, 35, &capCol, sizeof(capCol));
                }
            }
            HICON hBig = reinterpret_cast<HICON>(LoadImageA(
                GetModuleHandleA(nullptr), MAKEINTRESOURCEA(101), IMAGE_ICON, 32, 32, LR_DEFAULTCOLOR));
            HICON hSmall = reinterpret_cast<HICON>(LoadImageA(
                GetModuleHandleA(nullptr), MAKEINTRESOURCEA(101), IMAGE_ICON, 16, 16, LR_DEFAULTCOLOR));
            if (hBig) SendMessageA(hwnd, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(hBig));
            if (hSmall) SendMessageA(hwnd, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(hSmall));
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_SIZE:
            computeLayout(LOWORD(lParam), HIWORD(lParam));
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        case WM_MOUSEWHEEL: {
            int delta = static_cast<short>(HIWORD(wParam));
            s_scrollY = std::max(0, std::min(s_maxScroll, s_scrollY - (delta / 120) * S(42)));
            RECT rc; GetClientRect(hwnd, &rc);
            computeLayout(rc.right - rc.left, rc.bottom - rc.top);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        case WM_MOUSEMOVE: {
            POINT pt = {static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam))};
            int nhCat = -1;
            for (int i = 0; i < 6; ++i) {
                if (PtInRect(&s_catRects[i], pt)) { nhCat = i; break; }
            }
            int nhCard = -1;
            if (pt.y >= s_bodyTop) {
                for (size_t i = 0; i < s_cardRects.size(); ++i) {
                    if (PtInRect(&s_cardRects[i].second, pt)) { nhCard = s_cardRects[i].first; break; }
                }
            }
            if (nhCat != s_hoverCat || nhCard != s_hoverCard) {
                s_hoverCat = nhCat;
                s_hoverCard = nhCard;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            TRACKMOUSEEVENT tme = {sizeof(tme), TME_LEAVE, hwnd, 0};
            TrackMouseEvent(&tme);
            return 0;
        }
        case WM_MOUSELEAVE:
            if (s_hoverCat != -1 || s_hoverCard != -1) {
                s_hoverCat = -1;
                s_hoverCard = -1;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        case WM_LBUTTONUP: {
            POINT pt = {static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam))};
            for (int i = 0; i < 6; ++i) {
                if (PtInRect(&s_catRects[i], pt)) {
                    s_cat = i;
                    s_scrollY = 0;
                    RECT rc; GetClientRect(hwnd, &rc);
                    computeLayout(rc.right - rc.left, rc.bottom - rc.top);
                    InvalidateRect(hwnd, nullptr, FALSE);
                    return 0;
                }
            }
            if (pt.y >= s_bodyTop) {
                for (size_t i = 0; i < s_cardRects.size(); ++i) {
                    if (PtInRect(&s_cardRects[i].second, pt)) {
                        const auto& card = CHEAT_CARDS[s_cardRects[i].first];
                        if (card.insertCode && g_hwndEditor) {
                            g_errorLine = -1;
                            SendMessageA(g_hwndEditor, EM_REPLACESEL, TRUE, reinterpret_cast<LPARAM>(card.insertCode));
                            applySyntaxHighlighting();
                            s_toast = std::string("Inserted: ") + card.title;
                            g_statusMsg = s_toast;
                            if (g_hwndStatusBar) InvalidateRect(g_hwndStatusBar, nullptr, FALSE);
                            InvalidateRect(hwnd, nullptr, FALSE);
                        }
                        return 0;
                    }
                }
            }
            return 0;
        }
        case WM_KEYDOWN:
            if (wParam == VK_ESCAPE) { DestroyWindow(hwnd); return 0; }
            break;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            RECT rc; GetClientRect(hwnd, &rc);
            int w = rc.right - rc.left;
            int h = rc.bottom - rc.top;
            if (w <= 0 || h <= 0) { EndPaint(hwnd, &ps); return 0; }

            if (s_cardRects.empty()) computeLayout(w, h);

            HDC memDc = CreateCompatibleDC(hdc);
            HBITMAP memBmp = CreateCompatibleBitmap(hdc, w, h);
            HBITMAP oldBmp = reinterpret_cast<HBITMAP>(SelectObject(memDc, memBmp));

            RECT lrc = {0, 0, w, h};
            FillRect(memDc, &lrc, g_brVoid);

            Gdiplus::Graphics g(memDc);
            g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
            g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);

            SetBkMode(memDc, TRANSPARENT);

            // Scrollable cards clipped below header
            int bodyTop = s_bodyTop;
            HRGN clipRgn = CreateRectRgn(0, bodyTop, w, h);
            SelectClipRgn(memDc, clipRgn);
            g.SetClip(Gdiplus::Rect(0, bodyTop, w, h - bodyTop));

            for (size_t i = 0; i < s_cardRects.size(); ++i) {
                int ci = s_cardRects[i].first;
                const RECT& cr = s_cardRects[i].second;
                if (cr.bottom < bodyTop || cr.top > h) continue;
                const auto& card = CHEAT_CARDS[ci];
                bool hov = (s_hoverCard == ci);
                bool clickable = (card.insertCode != nullptr);

                COLORREF bg = hov ? RGB(22, 23, 30) : COL_BG_SURFACE;
                COLORREF brd = (hov && clickable) ? COL_ACCENT : (hov ? COL_BORDER_STR : COL_BORDER);
                fillRoundedRect(g, static_cast<Gdiplus::REAL>(cr.left), static_cast<Gdiplus::REAL>(cr.top),
                                static_cast<Gdiplus::REAL>(cr.right - cr.left),
                                static_cast<Gdiplus::REAL>(cr.bottom - cr.top),
                                8.0f, gpCol(bg), gpCol(brd), 1.0f);

                // Card Title
                HFONT oldF = reinterpret_cast<HFONT>(SelectObject(memDc, g_fontBold));
                SetTextColor(memDc, COL_TEXT_MAIN);
                RECT tr = {cr.left + S(14), cr.top + S(10), cr.right - S(72), cr.top + S(32)};
                DrawTextA(memDc, card.title, -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

                // Category badge pill
                int bw = S(48), bh = S(18);
                int bx = cr.right - bw - S(12), by = cr.top + S(12);
                fillRoundedRect(g, static_cast<Gdiplus::REAL>(bx), static_cast<Gdiplus::REAL>(by),
                                static_cast<Gdiplus::REAL>(bw), static_cast<Gdiplus::REAL>(bh),
                                9.0f, gpCol(COL_BG_VOID), gpCol(card.badgeCol, 140), 1.0f);
                SelectObject(memDc, g_fontSmall);
                SetTextColor(memDc, card.badgeCol);
                RECT br = {bx, by, bx + bw, by + bh};
                DrawTextA(memDc, card.badge, -1, &br, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

                // Inner code well
                int codeTop = cr.top + S(38);
                int codeBottom = cr.bottom - S(clickable ? 24 : 12);
                fillRoundedRect(g, static_cast<Gdiplus::REAL>(cr.left + S(12)), static_cast<Gdiplus::REAL>(codeTop),
                                static_cast<Gdiplus::REAL>((cr.right - cr.left) - S(24)),
                                static_cast<Gdiplus::REAL>(codeBottom - codeTop),
                                6.0f, gpCol(COL_BG_VOID), gpCol(COL_BORDER), 1.0f);

                SelectObject(memDc, g_fontCode);
                std::istringstream iss(card.body);
                std::string ln;
                int ly = codeTop + S(8);
                int lh = S(17);
                while (std::getline(iss, ln) && ly + lh <= codeBottom + S(2)) {
                    COLORREF lc = COL_TEXT_MAIN;
                    if (!ln.empty() && ln[0] == '#') lc = COL_SYN_PRE;
                    else if (ln.find("//") == 0) lc = COL_SYN_COM;
                    else if (card.cat == 5) lc = COL_TEXT_SUB;
                    else if (ln.find("class ") != std::string::npos || ln.find("template") != std::string::npos ||
                             ln.find("concept ") != std::string::npos || ln.find("using ") != std::string::npos) {
                        lc = COL_SYN_KW;
                    } else if (ln.find("cout") != std::string::npos || ln.find("cin") != std::string::npos ||
                               ln.find("return") != std::string::npos || ln.find("for ") != std::string::npos ||
                               ln.find("switch") != std::string::npos) {
                        lc = COL_SYN_CTRL;
                    }
                    SetTextColor(memDc, lc);
                    RECT lr = {cr.left + S(22), ly, cr.right - S(22), ly + lh};
                    DrawTextA(memDc, ln.c_str(), -1, &lr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
                    ly += lh;
                }

                if (clickable) {
                    SelectObject(memDc, g_fontSmall);
                    SetTextColor(memDc, hov ? COL_ACCENT : COL_TEXT_DIM);
                    RECT hr = {cr.left + S(14), cr.bottom - S(21), cr.right - S(14), cr.bottom - S(5)};
                    DrawTextA(memDc, hov ? "Click card to insert into editor ->" : "Click to insert",
                              -1, &hr, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
                }
                SelectObject(memDc, oldF);
            }

            // Slim dark scrollbar thumb
            if (s_maxScroll > 0) {
                int trackH = h - bodyTop - S(12);
                int thumbH = std::max(S(32), (trackH * (h - bodyTop)) / (h - bodyTop + s_maxScroll));
                int thumbY = bodyTop + S(6) + ((trackH - thumbH) * s_scrollY) / s_maxScroll;
                fillRoundedRect(g, static_cast<Gdiplus::REAL>(w - S(9)), static_cast<Gdiplus::REAL>(thumbY),
                                static_cast<Gdiplus::REAL>(S(5)), static_cast<Gdiplus::REAL>(thumbH),
                                2.5f, gpCol(COL_BORDER_STR), gpCol(COL_BORDER_STR), 0.0f);
            }

            SelectClipRgn(memDc, nullptr);
            DeleteObject(clipRgn);
            g.ResetClip();

            // Fixed Modern Header + Category Bar
            Gdiplus::SolidBrush hdrBr(gpCol(COL_BG_BASE));
            g.FillRectangle(&hdrBr, 0, 0, w, bodyTop);
            Gdiplus::Pen hdrSep(gpCol(COL_BORDER), 1.0f);
            g.DrawLine(&hdrSep, 0, bodyTop - 1, w, bodyTop - 1);

            fillRoundedRect(g, static_cast<Gdiplus::REAL>(S(20)), static_cast<Gdiplus::REAL>(S(15)),
                            static_cast<Gdiplus::REAL>(S(30)), static_cast<Gdiplus::REAL>(S(30)),
                            7.0f, gpCol(COL_BG_SURFACE), gpCol(COL_ACCENT, 160), 1.0f);
            drawVectorIcon(g, ID_BTN_CHEATSHEET, static_cast<float>(S(35)), static_cast<float>(S(30)), COL_ACCENT);

            HFONT oldF = reinterpret_cast<HFONT>(SelectObject(memDc, g_fontBold));
            SetTextColor(memDc, COL_TEXT_MAIN);
            RECT htr = {S(60), S(12), w - S(230), S(32)};
            DrawTextA(memDc, "Zaincompiler C++ Reference & Cheat Sheet", -1, &htr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

            SelectObject(memDc, g_fontSmall);
            SetTextColor(memDc, COL_TEXT_DIM);
            RECT hsr = {S(60), S(32), w - S(230), S(48)};
            DrawTextA(memDc, "Interactive quick cards  |  Click any snippet to insert at cursor  |  Esc to close",
                      -1, &hsr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

            if (!s_toast.empty()) {
                RECT tr = {w - S(220), S(18), w - S(20), S(40)};
                fillRoundedRect(g, static_cast<Gdiplus::REAL>(tr.left), static_cast<Gdiplus::REAL>(tr.top),
                                static_cast<Gdiplus::REAL>(tr.right - tr.left),
                                static_cast<Gdiplus::REAL>(tr.bottom - tr.top),
                                11.0f, gpCol(COL_OK_BG), gpCol(RGB(28, 86, 52)), 1.0f);
                SetTextColor(memDc, COL_OK);
                DrawTextA(memDc, s_toast.c_str(), -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
            }

            const char* catNames[6] = {"All", "I/O & Preproc", "Types & Loops", "OOP & Classes", "C++20/23", "Shortcuts"};
            for (int i = 0; i < 6; ++i) {
                bool act = (s_cat == i);
                bool hov = (s_hoverCat == i);
                COLORREF cbg = act ? COL_ACCENT : (hov ? COL_BG_HOVER : COL_BG_BTN);
                COLORREF cbrd = act ? COL_ACCENT : (hov ? COL_BORDER_STR : COL_BORDER);
                fillRoundedRect(g, static_cast<Gdiplus::REAL>(s_catRects[i].left), static_cast<Gdiplus::REAL>(s_catRects[i].top),
                                static_cast<Gdiplus::REAL>(s_catRects[i].right - s_catRects[i].left),
                                static_cast<Gdiplus::REAL>(s_catRects[i].bottom - s_catRects[i].top),
                                13.0f, gpCol(cbg), gpCol(cbrd), 1.0f);
                SetTextColor(memDc, act ? RGB(255, 255, 255) : (hov ? COL_TEXT_MAIN : COL_TEXT_SUB));
                DrawTextA(memDc, catNames[i], -1, &s_catRects[i], DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            }
            SelectObject(memDc, oldF);

            BitBlt(hdc, 0, 0, w, h, memDc, 0, 0, SRCCOPY);
            SelectObject(memDc, oldBmp);
            DeleteObject(memBmp);
            DeleteDC(memDc);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_DESTROY:
            g_hwndCheatWin = nullptr;
            return 0;
    }
    return DefWindowProcA(hwnd, msg, wParam, lParam);
}

void showCheatSheet() {
    if (g_hwndCheatWin && IsWindow(g_hwndCheatWin)) {
        ShowWindow(g_hwndCheatWin, SW_RESTORE);
        SetForegroundWindow(g_hwndCheatWin);
        return;
    }
    static bool reg = false;
    if (!reg) {
        WNDCLASSA wc = {};
        wc.lpfnWndProc = CheatWndProc;
        wc.hInstance = GetModuleHandleA(nullptr);
        wc.lpszClassName = "ZainCheatClass";
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        wc.hbrBackground = g_brVoid;
        RegisterClassA(&wc);
        reg = true;
    }
    RECT wa = {0, 0, 1280, 720};
    SystemParametersInfoA(SPI_GETWORKAREA, 0, &wa, 0);
    int availW = static_cast<int>(wa.right - wa.left);
    int availH = static_cast<int>(wa.bottom - wa.top);
    int cw = std::min(S(880), std::max(S(520), availW - 32));
    int ch = std::min(S(640), std::max(S(420), availH - 32));
    int cx = static_cast<int>(wa.left) + std::max(0, (availW - cw) / 2);
    int cy = static_cast<int>(wa.top) + std::max(0, (availH - ch) / 2);

    g_hwndCheatWin = CreateWindowExA(0, "ZainCheatClass",
        "Zaincompiler - C++ Reference & Cheat Sheet", WS_OVERLAPPEDWINDOW,
        cx, cy, cw, ch, g_hwndMain, nullptr, GetModuleHandleA(nullptr), nullptr);
    if (g_hwndCheatWin) {
        ShowWindow(g_hwndCheatWin, SW_SHOW);
        UpdateWindow(g_hwndCheatWin);
    }
}

// ============================================================================
// GDI+ Anti-Aliased Vector Icons & Owner-Drawn Controls
// ============================================================================

void drawVectorIcon(Gdiplus::Graphics& g, int id, float cx, float cy, COLORREF col, bool isActive) {
    Gdiplus::Pen p(gpCol(col), 1.4f);
    Gdiplus::SolidBrush b(gpCol(col));
    float u = static_cast<float>(S(1));

    if (id == ID_BTN_RUN) {
        Gdiplus::PointF tri[3] = {{cx - 3.5f * u, cy - 4.5f * u}, {cx + 5.0f * u, cy}, {cx - 3.5f * u, cy + 4.5f * u}};
        g.FillPolygon(&b, tri, 3);
    } else if (id == ID_BTN_BUILD) {
        // Hammer/wrench silhouette
        g.DrawLine(&p, cx - 4.0f * u, cy + 4.0f * u, cx + 2.5f * u, cy - 2.5f * u);
        g.DrawLine(&p, cx + 0.5f * u, cy - 4.5f * u, cx + 4.5f * u, cy - 0.5f * u);
        g.DrawLine(&p, cx + 2.5f * u, cy - 2.5f * u, cx + 4.0f * u, cy - 4.0f * u);
    } else if (id == ID_BTN_DEBUG) {
        // Bug icon
        g.DrawEllipse(&p, cx - 3.2f * u, cy - 2.5f * u, 6.4f * u, 7.2f * u);
        g.DrawArc(&p, cx - 2.2f * u, cy - 5.0f * u, 4.4f * u, 4.0f * u, 180.0f, 180.0f);
        g.DrawLine(&p, cx - 5.5f * u, cy - 0.5f * u, cx - 3.2f * u, cy);
        g.DrawLine(&p, cx + 3.2f * u, cy, cx + 5.5f * u, cy - 0.5f * u);
        g.DrawLine(&p, cx - 5.5f * u, cy + 2.5f * u, cx - 3.2f * u, cy + 2.0f * u);
        g.DrawLine(&p, cx + 3.2f * u, cy + 2.0f * u, cx + 5.5f * u, cy + 2.5f * u);
    } else if (id == ID_BTN_CHEATSHEET) {
        // Open book icon
        g.DrawRectangle(&p, cx - 5.5f * u, cy - 4.0f * u, 5.5f * u, 8.0f * u);
        g.DrawRectangle(&p, cx, cy - 4.0f * u, 5.5f * u, 8.0f * u);
    } else if (id == ID_BTN_OPEN) {
        // Folder icon
        Gdiplus::PointF pts[6] = {
            {cx - 5.5f * u, cy - 3.5f * u}, {cx - 1.5f * u, cy - 3.5f * u},
            {cx, cy - 1.8f * u}, {cx + 5.5f * u, cy - 1.8f * u},
            {cx + 5.5f * u, cy + 4.0f * u}, {cx - 5.5f * u, cy + 4.0f * u}
        };
        g.DrawPolygon(&p, pts, 6);
    } else if (id == ID_BTN_SAVE) {
        // Floppy save icon
        g.DrawRectangle(&p, cx - 4.8f * u, cy - 4.8f * u, 9.6f * u, 9.6f * u);
        g.DrawRectangle(&p, cx - 2.5f * u, cy - 4.8f * u, 5.0f * u, 3.5f * u);
        g.DrawRectangle(&p, cx - 2.5f * u, cy + 0.5f * u, 5.0f * u, 4.3f * u);
    } else if (id == ID_BTN_PALETTE) {
        // Magnifying glass
        g.DrawEllipse(&p, cx - 4.5f * u, cy - 4.5f * u, 7.2f * u, 7.2f * u);
        g.DrawLine(&p, cx + 1.5f * u, cy + 1.5f * u, cx + 5.0f * u, cy + 5.0f * u);
    } else if (id == ID_RAIL_FILES) {
        Gdiplus::Pen rp(gpCol(isActive ? COL_TEXT_MAIN : COL_TEXT_DIM), 1.5f);
        Gdiplus::PointF pts[5] = {
            {cx - 6.0f * u, cy - 7.5f * u}, {cx + 2.0f * u, cy - 7.5f * u},
            {cx + 6.0f * u, cy - 3.5f * u}, {cx + 6.0f * u, cy + 7.5f * u},
            {cx - 6.0f * u, cy + 7.5f * u}
        };
        g.DrawPolygon(&rp, pts, 5);
        g.DrawLine(&rp, cx + 2.0f * u, cy - 7.5f * u, cx + 2.0f * u, cy - 3.5f * u);
        g.DrawLine(&rp, cx + 2.0f * u, cy - 3.5f * u, cx + 6.0f * u, cy - 3.5f * u);
    } else if (id == ID_RAIL_OUTLINE) {
        Gdiplus::Pen rp(gpCol(isActive ? COL_TEXT_MAIN : COL_TEXT_DIM), 1.6f);
        g.DrawLine(&rp, cx - 6.5f * u, cy - 5.0f * u, cx + 6.5f * u, cy - 5.0f * u);
        g.DrawLine(&rp, cx - 3.5f * u, cy,            cx + 6.5f * u, cy);
        g.DrawLine(&rp, cx - 1.5f * u, cy + 5.0f * u, cx + 6.5f * u, cy + 5.0f * u);
    } else if (id == ID_RAIL_SNIPPETS) {
        Gdiplus::Pen rp(gpCol(isActive ? COL_TEXT_MAIN : COL_TEXT_DIM), 1.5f);
        // </> brackets
        g.DrawLine(&rp, cx - 4.0f * u, cy - 4.0f * u, cx - 7.5f * u, cy);
        g.DrawLine(&rp, cx - 7.5f * u, cy, cx - 4.0f * u, cy + 4.0f * u);
        g.DrawLine(&rp, cx + 4.0f * u, cy - 4.0f * u, cx + 7.5f * u, cy);
        g.DrawLine(&rp, cx + 7.5f * u, cy, cx + 4.0f * u, cy + 4.0f * u);
        g.DrawLine(&rp, cx + 1.5f * u, cy - 5.5f * u, cx - 1.5f * u, cy + 5.5f * u);
    }
}

void drawOwnerButton(const DRAWITEMSTRUCT* dis) {
    HDC hdc = dis->hDC;
    RECT rc = dis->rcItem;
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    int id = static_cast<int>(dis->CtlID);
    bool pressed = (dis->itemState & ODS_SELECTED) != 0;
    bool hovered = (dis->hwndItem == g_hoverHwnd);

    HDC memDc = CreateCompatibleDC(hdc);
    HBITMAP memBmp = CreateCompatibleBitmap(hdc, w, h);
    HBITMAP oldBmp = reinterpret_cast<HBITMAP>(SelectObject(memDc, memBmp));

    // Fill parent background first so rounded corners blend cleanly
    HBRUSH parentBr = (id >= ID_RAIL_FILES && id <= ID_RAIL_SNIPPETS) ? g_brRail : g_brBase;
    RECT lrc = {0, 0, w, h};
    FillRect(memDc, &lrc, parentBr);

    Gdiplus::Graphics g(memDc);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);

    char buf[128] = {0};
    GetWindowTextA(dis->hwndItem, buf, sizeof(buf) - 1);
    SetBkMode(memDc, TRANSPARENT);

    if (id >= ID_RAIL_FILES && id <= ID_RAIL_SNIPPETS) {
        bool active = (id - ID_RAIL_FILES == g_sideView);
        if (active || hovered) {
            fillRoundedRect(g, static_cast<Gdiplus::REAL>(S(5)), 2.0f,
                            static_cast<Gdiplus::REAL>(w - S(10)), static_cast<Gdiplus::REAL>(h - 4),
                            6.0f, gpCol(active ? COL_BG_SURFACE : COL_BG_HOVER), Gdiplus::Color(0, 0, 0, 0), 0.0f);
        }
        if (active) {
            Gdiplus::SolidBrush barBr(gpCol(COL_ACCENT));
            g.FillRectangle(&barBr, 0.0f, static_cast<float>(S(6)), static_cast<float>(S(2)), static_cast<float>(h - S(12)));
        }
        drawVectorIcon(g, id, w * 0.5f, h * 0.5f, active ? COL_TEXT_MAIN : COL_TEXT_DIM, active);
    } else if (id == ID_BTN_RUN) {
        COLORREF fill = pressed ? RGB(29, 78, 216) : (hovered ? COL_ACCENT_HOV : COL_ACCENT);
        fillRoundedRect(g, 0.5f, 0.5f, w - 1.5f, h - 1.5f, 6.0f, gpCol(fill), gpCol(fill), 1.0f);
        drawVectorIcon(g, id, static_cast<float>(S(16)), h * 0.5f, RGB(255, 255, 255));
        SetTextColor(memDc, RGB(255, 255, 255));
        HFONT oldF = reinterpret_cast<HFONT>(SelectObject(memDc, g_fontBold));
        RECT tr = {S(24), 0, w - S(8), h};
        DrawTextA(memDc, buf, -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(memDc, oldF);
    } else if (id == ID_BTN_PALETTE) {
        COLORREF fill = hovered ? COL_BG_SURFACE : COL_BG_VOID;
        COLORREF brd = hovered ? COL_BORDER_STR : COL_BORDER;
        fillRoundedRect(g, 0.5f, 0.5f, w - 1.5f, h - 1.5f, 6.0f, gpCol(fill), gpCol(brd), 1.0f);
        drawVectorIcon(g, id, static_cast<float>(S(15)), h * 0.5f, COL_TEXT_DIM);

        SetTextColor(memDc, COL_TEXT_SUB);
        HFONT oldF = reinterpret_cast<HFONT>(SelectObject(memDc, g_fontUi));
        bool showKeycap = (w >= S(150));
        RECT tr = {S(28), 0, w - (showKeycap ? S(54) : S(8)), h};
        DrawTextA(memDc, "Search commands or files...", -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

        if (showKeycap) {
            int kw = S(44), kh = S(18);
            int kx = w - kw - S(6), ky = (h - kh) / 2;
            fillRoundedRect(g, static_cast<Gdiplus::REAL>(kx), static_cast<Gdiplus::REAL>(ky),
                            static_cast<Gdiplus::REAL>(kw), static_cast<Gdiplus::REAL>(kh),
                            4.0f, gpCol(COL_BG_SURFACE), gpCol(COL_BORDER_STR), 1.0f);
            SelectObject(memDc, g_fontSmall);
            SetTextColor(memDc, COL_TEXT_DIM);
            RECT kr = {kx, ky, kx + kw, ky + kh};
            DrawTextA(memDc, "Ctrl+K", -1, &kr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
        SelectObject(memDc, oldF);
    } else if (id == ID_BTN_OPT) {
        COLORREF fill = hovered ? COL_BG_HOVER : COL_BG_BTN;
        COLORREF brd = g_optO2 ? COL_BORDER_STR : COL_BORDER;
        fillRoundedRect(g, 0.5f, 0.5f, w - 1.5f, h - 1.5f, 6.0f, gpCol(fill), gpCol(brd), 1.0f);

        // Toggle track + knob
        float tw = static_cast<float>(S(26)), th = static_cast<float>(S(14));
        float tx = static_cast<float>(S(9)), ty = (h - th) * 0.5f;
        COLORREF trackCol = g_optO2 ? COL_ACCENT : RGB(45, 45, 54);
        fillRoundedRect(g, tx, ty, tw, th, th * 0.5f, gpCol(trackCol), gpCol(trackCol), 1.0f);
        float kr = static_cast<float>(S(5));
        float kx = g_optO2 ? (tx + tw - kr * 2.0f - 2.0f) : (tx + 2.0f);
        Gdiplus::SolidBrush knobBr(gpCol(g_optO2 ? RGB(255, 255, 255) : COL_TEXT_SUB));
        g.FillEllipse(&knobBr, kx, ty + (th - kr * 2.0f) * 0.5f, kr * 2.0f, kr * 2.0f);

        SetTextColor(memDc, g_optO2 ? COL_TEXT_MAIN : COL_TEXT_SUB);
        HFONT oldF = reinterpret_cast<HFONT>(SelectObject(memDc, g_fontSmall));
        RECT tr = {S(40), 0, w - S(6), h};
        DrawTextA(memDc, "-O2 Opt", -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        SelectObject(memDc, oldF);
    } else if (id >= ID_ED_TAB_BASE && id < ID_ED_TAB_BASE + 8) {
        int tIdx = id - ID_ED_TAB_BASE;
        bool active = (tIdx == g_activeEdTab);
        if (active) {
            Gdiplus::GraphicsPath tp;
            addTopRoundedTabPath(tp, 0.5f, 2.0f, w - 1.5f, static_cast<float>(h), 6.0f);
            Gdiplus::SolidBrush tbr(gpCol(COL_BG_VOID));
            g.FillPath(&tbr, &tp);
            Gdiplus::Pen tpen(gpCol(COL_BORDER), 1.0f);
            g.DrawPath(&tpen, &tp);

            Gdiplus::SolidBrush accBr(gpCol(COL_ACCENT));
            g.FillRectangle(&accBr, 4.0f, 2.0f, w - 8.0f, 2.0f);
        } else {
            Gdiplus::SolidBrush tbr(gpCol(hovered ? COL_BG_SURFACE : COL_BG_BASE));
            g.FillRectangle(&tbr, 0, 2, w, h - 2);
        }

        // Tiny blue C++ indicator dot
        Gdiplus::SolidBrush dotBr(gpCol(active ? COL_ACCENT : COL_TEXT_DIM));
        float dr = static_cast<float>(S(3));
        g.FillEllipse(&dotBr, static_cast<float>(S(11)), h * 0.5f - dr + 1.0f, dr * 2.0f, dr * 2.0f);

        SetTextColor(memDc, active ? COL_TEXT_MAIN : (hovered ? COL_TEXT_SUB : COL_TEXT_DIM));
        HFONT oldF = reinterpret_cast<HFONT>(SelectObject(memDc, g_fontUi));
        RECT tr = {S(22), S(2), w - S(22), h};
        DrawTextA(memDc, buf, -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
        SelectObject(memDc, oldF);

        // Always render crisp vector close 'x' button
        float xcx = static_cast<float>(w - S(13));
        float xcy = h * 0.5f + 1.0f;
        float xr = static_cast<float>(S(3));
        Gdiplus::Pen xpen(gpCol(hovered ? COL_TEXT_MAIN : COL_TEXT_DIM), 1.3f);
        g.DrawLine(&xpen, xcx - xr, xcy - xr, xcx + xr, xcy + xr);
        g.DrawLine(&xpen, xcx - xr, xcy + xr, xcx + xr, xcy - xr);
    } else if (id >= ID_INSP_TAB_BASE && id < ID_INSP_TAB_BASE + 8) {
        int iIdx = id - ID_INSP_TAB_BASE;
        bool active = (iIdx == g_activeInspTab);
        if (hovered && !active) {
            Gdiplus::SolidBrush hbr(gpCol(COL_BG_SURFACE));
            g.FillRectangle(&hbr, 2, 2, w - 4, h - 4);
        }
        if (active) {
            Gdiplus::SolidBrush acc(gpCol(COL_ACCENT));
            g.FillRectangle(&acc, 4.0f, static_cast<float>(h - 2), w - 8.0f, 2.0f);
        }
        SetTextColor(memDc, active ? COL_TEXT_MAIN : (hovered ? COL_TEXT_SUB : COL_TEXT_DIM));
        HFONT useFont = active ? g_fontBold : g_fontUi;
        HFONT oldF = reinterpret_cast<HFONT>(SelectObject(memDc, useFont));
        RECT calcRc = {0, 0, w, h - 2};
        DrawTextA(memDc, buf, -1, &calcRc, DT_CENTER | DT_SINGLELINE | DT_CALCRECT | DT_NOPREFIX);
        if (calcRc.right - calcRc.left > w - S(4)) {
            SelectObject(memDc, g_fontSmall);
        }
        RECT tr = {S(2), 0, w - S(2), h - 2};
        DrawTextA(memDc, buf, -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
        SelectObject(memDc, oldF);
    } else if (id >= ID_CHIP_BASE && id < ID_CHIP_BASE + 6) {
        COLORREF fill = pressed ? COL_BG_HOVER : (hovered ? RGB(26, 26, 33) : COL_BG_SURFACE);
        COLORREF brd = hovered ? COL_BORDER_STR : COL_BORDER;
        fillRoundedRect(g, 0.5f, 0.5f, w - 1.5f, h - 1.5f, 6.0f, gpCol(fill), gpCol(brd), 1.0f);
        SetTextColor(memDc, hovered ? COL_TEXT_MAIN : COL_TEXT_SUB);
        HFONT oldF = reinterpret_cast<HFONT>(SelectObject(memDc, g_fontSmall));
        RECT tr = {S(10), 0, w - S(6), h};
        DrawTextA(memDc, buf, -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(memDc, oldF);
    } else if (id == ID_BTN_BP || id == ID_BTN_CLEAR_TERM || id == ID_BTN_NEW_TAB) {
        COLORREF fill = pressed ? COL_BG_HOVER : (hovered ? RGB(30, 30, 38) : COL_BG_BTN);
        COLORREF brd = hovered ? COL_BORDER_STR : COL_BORDER;
        fillRoundedRect(g, 0.5f, 0.5f, w - 1.5f, h - 1.5f, 6.0f, gpCol(fill), gpCol(brd), 1.0f);
        SetTextColor(memDc, hovered ? COL_TEXT_MAIN : COL_TEXT_SUB);
        HFONT oldF = reinterpret_cast<HFONT>(SelectObject(memDc, g_fontSmall));
        RECT tr = {0, 0, w, h};
        DrawTextA(memDc, buf, -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(memDc, oldF);
    } else {
        // Secondary toolbar buttons with optional vector icon
        COLORREF fill = pressed ? COL_BG_HOVER : (hovered ? RGB(34, 34, 42) : COL_BG_BTN);
        COLORREF brd = hovered ? RGB(62, 62, 74) : COL_BORDER_STR;
        fillRoundedRect(g, 0.5f, 0.5f, w - 1.5f, h - 1.5f, 6.0f, gpCol(fill), gpCol(brd), 1.0f);

        bool hasIcon = (id == ID_BTN_BUILD || id == ID_BTN_DEBUG || id == ID_BTN_CHEATSHEET ||
                        id == ID_BTN_OPEN || id == ID_BTN_SAVE);
        if (hasIcon) {
            drawVectorIcon(g, id, static_cast<float>(S(15)), h * 0.5f, COL_TEXT_SUB);
        }
        SetTextColor(memDc, (id == ID_BTN_STOP) ? COL_ERR_OUT : COL_TEXT_MAIN);
        HFONT oldF = reinterpret_cast<HFONT>(SelectObject(memDc, g_fontUi));
        RECT tr = {hasIcon ? S(27) : 0, 0, w - S(4), h};
        DrawTextA(memDc, buf, -1, &tr, (hasIcon ? DT_LEFT : DT_CENTER) | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(memDc, oldF);
    }

    BitBlt(hdc, rc.left, rc.top, w, h, memDc, 0, 0, SRCCOPY);
    SelectObject(memDc, oldBmp);
    DeleteObject(memBmp);
    DeleteDC(memDc);
}

void drawPipelineBar(HDC hdc, const RECT& rc) {
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    HDC memDc = CreateCompatibleDC(hdc);
    HBITMAP memBmp = CreateCompatibleBitmap(hdc, w, h);
    HBITMAP oldBmp = reinterpret_cast<HBITMAP>(SelectObject(memDc, memBmp));

    RECT lrc = {0, 0, w, h};
    FillRect(memDc, &lrc, g_brBase);

    Gdiplus::Graphics g(memDc);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);

    Gdiplus::Pen bpen(gpCol(COL_BORDER), 1.0f);
    g.DrawLine(&bpen, 0, h - 1, w, h - 1);

    struct StageView { const char* name; const StageStatus* st; };
    StageView stages[7] = {
        {"lex",    &g_artifacts.stages.lex},
        {"parse",  &g_artifacts.stages.parse},
        {"sema",   &g_artifacts.stages.semantic},
        {"opt",    &g_artifacts.stages.optimize},
        {"cfg",    &g_artifacts.stages.cfg},
        {"x86-64", &g_artifacts.stages.x86},
        {"vm",     &g_artifacts.stages.vm}
    };

    SetBkMode(memDc, TRANSPARENT);
    HFONT oldFont = reinterpret_cast<HFONT>(SelectObject(memDc, g_fontSmall));
    int x = S(12);
    float cy = h * 0.5f;
    Gdiplus::Pen chevPen(gpCol(COL_TEXT_DIM, 160), 1.2f);

    for (int i = 0; i < 7; ++i) {
        const std::string& status = stages[i].st->status;
        COLORREF dotCol = COL_TEXT_DIM;
        COLORREF txtCol = COL_TEXT_DIM;
        if (status == "ok") { dotCol = COL_OK; txtCol = COL_TEXT_SUB; }
        else if (status == "error") { dotCol = COL_ERR; txtCol = COL_ERR; }

        float dr = static_cast<float>(S(3));
        Gdiplus::SolidBrush db(gpCol(dotCol));
        g.FillEllipse(&db, static_cast<float>(x), cy - dr, dr * 2.0f, dr * 2.0f);
        x += S(10);

        std::string label = stages[i].name;
        if (status == "ok" && stages[i].st->ms >= 0.01) {
            std::ostringstream oss;
            oss << label << " " << std::fixed << std::setprecision(1) << stages[i].st->ms << "ms";
            label = oss.str();
        }
        SetTextColor(memDc, txtCol);
        RECT tr = {x, 0, x + S(120), h};
        DrawTextA(memDc, label.c_str(), -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_CALCRECT);
        tr.top = 0; tr.bottom = h;
        DrawTextA(memDc, label.c_str(), -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        x = tr.right + S(7);

        if (i < 6) {
            float cx = static_cast<float>(x);
            float cu = static_cast<float>(S(2));
            g.DrawLine(&chevPen, cx, cy - cu * 1.3f, cx + cu * 1.3f, cy);
            g.DrawLine(&chevPen, cx + cu * 1.3f, cy, cx, cy + cu * 1.3f);
            x += S(9);
        }
    }
    SelectObject(memDc, oldFont);

    BitBlt(hdc, rc.left, rc.top, w, h, memDc, 0, 0, SRCCOPY);
    SelectObject(memDc, oldBmp);
    DeleteObject(memBmp);
    DeleteDC(memDc);
}

void drawExitBadgeBar(HDC hdc, const RECT& rc) {
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    HDC memDc = CreateCompatibleDC(hdc);
    HBITMAP memBmp = CreateCompatibleBitmap(hdc, w, h);
    HBITMAP oldBmp = reinterpret_cast<HBITMAP>(SelectObject(memDc, memBmp));

    RECT lrc = {0, 0, w, h};
    FillRect(memDc, &lrc, g_brVoid);

    Gdiplus::Graphics g(memDc);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);

    bool ok = !g_artifacts.hasError && (g_artifacts.returnValue == 0);
    COLORREF pillBg = ok ? COL_OK_BG : COL_ERR_BG;
    COLORREF pillFg = ok ? COL_OK : COL_ERR_OUT;
    COLORREF pillBrd = ok ? RGB(28, 86, 52) : RGB(110, 38, 42);

    double totalMs = g_artifacts.stages.lex.ms + g_artifacts.stages.parse.ms +
                     g_artifacts.stages.semantic.ms + g_artifacts.stages.optimize.ms +
                     g_artifacts.stages.cfg.ms + g_artifacts.stages.x86.ms +
                     g_artifacts.stages.vm.ms;
    std::ostringstream oss;
    oss << "Process exited with status " << g_artifacts.returnValue;
    if (totalMs >= 0.05) {
        oss << "  (" << std::fixed << std::setprecision(1) << totalMs << " ms)";
    }
    std::string msg = oss.str();

    HFONT oldF = reinterpret_cast<HFONT>(SelectObject(memDc, g_fontSmall));
    RECT calc = {0, 0, w, h};
    DrawTextA(memDc, msg.c_str(), -1, &calc, DT_LEFT | DT_SINGLELINE | DT_CALCRECT);
    int pillW = std::min(w - S(20), static_cast<int>(calc.right - calc.left) + S(32));
    int pillH = S(22);
    int px = S(12), py = (h - pillH) / 2;

    fillRoundedRect(g, static_cast<Gdiplus::REAL>(px), static_cast<Gdiplus::REAL>(py),
                    static_cast<Gdiplus::REAL>(pillW), static_cast<Gdiplus::REAL>(pillH),
                    static_cast<Gdiplus::REAL>(pillH / 2), gpCol(pillBg), gpCol(pillBrd), 1.0f);

    Gdiplus::SolidBrush dotBr(gpCol(pillFg));
    float dr = static_cast<float>(S(3));
    g.FillEllipse(&dotBr, static_cast<float>(px + S(10)), py + pillH * 0.5f - dr, dr * 2.0f, dr * 2.0f);

    SetBkMode(memDc, TRANSPARENT);
    SetTextColor(memDc, pillFg);
    RECT tr = {px + S(20), py, px + pillW - S(8), py + pillH};
    DrawTextA(memDc, msg.c_str(), -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    SelectObject(memDc, oldF);

    BitBlt(hdc, rc.left, rc.top, w, h, memDc, 0, 0, SRCCOPY);
    SelectObject(memDc, oldBmp);
    DeleteObject(memBmp);
    DeleteDC(memDc);
}

void drawStatusBar(HDC hdc, const RECT& rc) {
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    HDC memDc = CreateCompatibleDC(hdc);
    HBITMAP memBmp = CreateCompatibleBitmap(hdc, w, h);
    HBITMAP oldBmp = reinterpret_cast<HBITMAP>(SelectObject(memDc, memBmp));

    RECT lrc = {0, 0, w, h};
    FillRect(memDc, &lrc, g_brBase);
    HPEN pen = CreatePen(PS_SOLID, 1, COL_BORDER);
    HPEN oldPen = reinterpret_cast<HPEN>(SelectObject(memDc, pen));
    MoveToEx(memDc, 0, 0, nullptr);
    LineTo(memDc, w, 0);
    SelectObject(memDc, oldPen);
    DeleteObject(pen);

    int ln = 1, col = 1;
    getCursorLnCol(ln, col);

    std::ostringstream left;
    left << "   Cheat Sheet (F1)   |   " << g_artifacts.errCount << " errors, "
         << g_artifacts.warnCount << " warnings   |   " << g_statusMsg;

    std::ostringstream right;
    right << curTab().breakpoints.size() << " breakpoints   |   Ln " << ln << ", Col " << col
          << "   |   Zaincompiler   ";

    SetBkMode(memDc, TRANSPARENT);
    HFONT oldFont = reinterpret_cast<HFONT>(SelectObject(memDc, g_fontSmall));
    SetTextColor(memDc, COL_TEXT_SUB);
    RECT textL = {0, 0, w, h - S(2)};
    DrawTextA(memDc, left.str().c_str(), -1, &textL, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SetTextColor(memDc, COL_TEXT_DIM);
    RECT textR = {0, 0, w, h - S(2)};
    DrawTextA(memDc, right.str().c_str(), -1, &textR, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(memDc, oldFont);

    BitBlt(hdc, rc.left, rc.top, w, h, memDc, 0, 0, SRCCOPY);
    SelectObject(memDc, oldBmp);
    DeleteObject(memBmp);
    DeleteDC(memDc);
}

void layoutControls(int w, int h) {
    const int topbarH = S(42);
    const int statusH = S(28);
    const int railW = S(44);
    const int sideW = S(224);
    const int splitW = S(5);
    const int edTabH = S(34);
    const int stdinH = S(34);
    const int gutterW = S(56);
    const int pipeH = S(34);
    const int inspTabH = S(34);
    const int paneBarH = S(32);

    // Topbar: place right-side buttons first, then fit Command Palette cleanly in remaining space
    int rx = w - S(12);
    auto placeRight = [&](HWND b, int bw) {
        if (!b) return;
        rx -= bw;
        MoveWindow(b, rx, S(7), bw, S(28), TRUE);
        rx -= S(6);
    };
    placeRight(g_btnSave, S(72));
    placeRight(g_btnOpen, S(74));
    placeRight(g_btnCheat, S(112));
    rx -= S(10); // divider gap
    placeRight(g_btnOpt, S(96));
    rx -= S(10); // divider gap
    if (g_artifacts.debugging) {
        placeRight(g_btnStop, S(54));
        placeRight(g_btnCont, S(74));
        placeRight(g_btnStep, S(56));
    }
    placeRight(g_btnDebug, S(80));
    placeRight(g_btnBuild, S(76));
    placeRight(g_btnRun, S(76));

    if (g_btnPalette) {
        int palLeft = S(186);
        int palAvail = std::max(0, (rx - S(6)) - palLeft);
        if (palAvail >= S(48)) {
            ShowWindow(g_btnPalette, SW_SHOW);
            MoveWindow(g_btnPalette, palLeft, S(7), std::min(S(245), palAvail), S(28), TRUE);
        } else {
            ShowWindow(g_btnPalette, SW_HIDE);
        }
    }

    const int bodyY = topbarH;
    const int bodyH = std::max(S(120), h - topbarH - statusH);

    // Activity Rail
    if (g_railBtns[0]) MoveWindow(g_railBtns[0], 0, bodyY + S(8),  railW, S(36), TRUE);
    if (g_railBtns[1]) MoveWindow(g_railBtns[1], 0, bodyY + S(48), railW, S(36), TRUE);
    if (g_railBtns[2]) MoveWindow(g_railBtns[2], 0, bodyY + S(88), railW, S(36), TRUE);

    // Sidebar
    const int sideX = railW + 1;
    if (g_lblSideHdr)  MoveWindow(g_lblSideHdr, sideX, bodyY, sideW - S(34), S(32), TRUE);
    if (g_btnNewTab)   MoveWindow(g_btnNewTab, sideX + sideW - S(32), bodyY + S(5), S(24), S(22), TRUE);
    if (g_lblSideSub1) MoveWindow(g_lblSideSub1, sideX, bodyY + S(34), sideW - 1, S(22), TRUE);

    int chipsH = (g_sideView == 0) ? S(122) : 0;
    int listH = std::max(S(60), bodyH - S(58) - chipsH);
    if (g_hwndSideList) MoveWindow(g_hwndSideList, sideX + 1, bodyY + S(56), sideW - 2, listH, TRUE);

    if (g_sideView == 0) {
        int sub2Y = bodyY + S(56) + listH;
        if (g_lblSideSub2) MoveWindow(g_lblSideSub2, sideX, sub2Y, sideW - 1, S(24), TRUE);
        int chipW = (sideW - S(22)) / 2;
        for (int i = 0; i < 6; ++i) {
            int cx = sideX + S(8) + (i % 2) * (chipW + S(6));
            int cy = sub2Y + S(26) + (i / 2) * S(30);
            if (g_chipBtns[i]) MoveWindow(g_chipBtns[i], cx, cy, chipW, S(24), TRUE);
        }
    }

    // Center & Right Split
    const int workX = sideX + sideW;
    const int workW = std::max(S(400), w - workX);
    int edColW = static_cast<int>((workW - splitW) * g_splitRatio);
    if (edColW < S(260)) edColW = S(260);
    if (workW - splitW - edColW < S(340)) edColW = workW - splitW - S(340);

    g_rectSplit = {workX + edColW, bodyY, workX + edColW + splitW, bodyY + bodyH};

    // Editor Column
    int tx = workX + S(4);
    for (size_t i = 0; i < 8; ++i) {
        if (i < g_tabs.size() && g_edTabBtns[i]) {
            MoveWindow(g_edTabBtns[i], tx, bodyY, S(120), edTabH, TRUE);
            tx += S(122);
        }
    }
    int edTextH = std::max(S(80), bodyH - edTabH - stdinH);
    if (g_hwndGutter) MoveWindow(g_hwndGutter, workX, bodyY + edTabH, gutterW, edTextH, TRUE);
    if (g_hwndEditor) MoveWindow(g_hwndEditor, workX + gutterW, bodyY + edTabH, edColW - gutterW, edTextH, TRUE);

    int stdinY = bodyY + edTabH + edTextH;
    if (g_lblStdinTag) MoveWindow(g_lblStdinTag, workX + S(10), stdinY + S(6), S(48), S(22), TRUE);
    if (g_hwndStdin)   MoveWindow(g_hwndStdin, workX + S(64), stdinY + S(6), edColW - S(72), S(22), TRUE);

    // Right Inspector Column
    const int inspX = workX + edColW + splitW;
    const int inspW = std::max(S(320), w - inspX);

    if (g_hwndPipeBar) MoveWindow(g_hwndPipeBar, inspX, bodyY, inspW, pipeH, TRUE);

    static const int weights[8] = {60, 88, 66, 58, 42, 62, 70, 52};
    int totalWeight = 0;
    for (int i = 0; i < 8; ++i) totalWeight += weights[i];
    int ix = inspX;
    for (int i = 0; i < 8; ++i) {
        int bw = (i == 7) ? (inspX + inspW - ix) : (inspW * weights[i]) / totalWeight;
        if (g_inspTabBtns[i]) MoveWindow(g_inspTabBtns[i], ix, bodyY + pipeH, bw, inspTabH, TRUE);
        ix += bw;
    }

    int paneY = bodyY + pipeH + inspTabH;
    if (g_lblPaneBar)   MoveWindow(g_lblPaneBar, inspX, paneY, inspW - S(124), paneBarH, TRUE);
    if (g_btnBpQuick)   MoveWindow(g_btnBpQuick, inspX + inspW - S(118), paneY + S(4), S(56), S(24), TRUE);
    if (g_btnClearTerm) MoveWindow(g_btnClearTerm, inspX + inspW - S(58), paneY + S(4), S(48), S(24), TRUE);

    int outY = paneY + paneBarH;
    int outH = std::max(S(80), bodyH - (pipeH + inspTabH + paneBarH));
    int graphH = (g_activeInspTab == 2) ? std::min(S(155), outH / 2) : 0;
    int badgeH = (g_activeInspTab == 0 && g_artifacts.compiledOk) ? S(34) : 0;

    if (g_hwndCfgGraph) MoveWindow(g_hwndCfgGraph, inspX, outY, inspW, graphH, TRUE);
    if (g_hwndOutput) MoveWindow(g_hwndOutput, inspX, outY + graphH, inspW, outH - graphH - badgeH, TRUE);
    if (g_hwndExitBadge) MoveWindow(g_hwndExitBadge, inspX, outY + outH - badgeH, inspW, badgeH, TRUE);

    if (g_hwndStatusBar) MoveWindow(g_hwndStatusBar, 0, h - statusH, w, statusH, TRUE);
}

void handleEditorEnterKey() {
    CHARRANGE cr = {};
    SendMessageA(g_hwndEditor, EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&cr));
    int lineIdx = static_cast<int>(SendMessageA(g_hwndEditor, EM_EXLINEFROMCHAR, 0, cr.cpMin));
    int lineStart = static_cast<int>(SendMessageA(g_hwndEditor, EM_LINEINDEX, lineIdx, 0));
    int lineLen = static_cast<int>(SendMessageA(g_hwndEditor, EM_LINELENGTH, lineStart, 0));

    std::string lineText;
    if (lineLen > 0) {
        std::vector<char> buf(static_cast<size_t>(lineLen) + 4, '\0');
        *reinterpret_cast<WORD*>(buf.data()) = static_cast<WORD>(lineLen + 1);
        int copied = static_cast<int>(SendMessageA(g_hwndEditor, EM_GETLINE, lineIdx, reinterpret_cast<LPARAM>(buf.data())));
        lineText.assign(buf.data(), buf.data() + copied);
    }

    std::string indent;
    for (char c : lineText) {
        if (c == ' ' || c == '\t') indent += c;
        else break;
    }

    int col = std::max(0, std::min(static_cast<int>(lineText.size()), static_cast<int>(cr.cpMin - lineStart)));
    std::string before = lineText.substr(0, static_cast<size_t>(col));
    while (!before.empty() && (before.back() == ' ' || before.back() == '\t' || before.back() == '\r')) before.pop_back();
    if (!before.empty() && before.back() == '{') indent += "    ";

    std::string ins = "\r\n" + indent;
    SendMessageA(g_hwndEditor, EM_REPLACESEL, TRUE, reinterpret_cast<LPARAM>(ins.c_str()));
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CREATE: {
            HDC tmpDc = GetDC(hwnd);
            g_dpiScale = static_cast<double>(GetDeviceCaps(tmpDc, LOGPIXELSX)) / 96.0;
            ReleaseDC(hwnd, tmpDc);
            if (g_dpiScale < 1.0) g_dpiScale = 1.0;

            g_brVoid    = CreateSolidBrush(COL_BG_VOID);
            g_brRail    = CreateSolidBrush(COL_BG_RAIL);
            g_brBase    = CreateSolidBrush(COL_BG_BASE);
            g_brSurface = CreateSolidBrush(COL_BG_SURFACE);
            g_brBorder  = CreateSolidBrush(COL_BORDER);

            if (isFontInstalled("Cascadia Code")) g_codeFontName = "Cascadia Code";
            else if (isFontInstalled("JetBrains Mono")) g_codeFontName = "JetBrains Mono";
            else g_codeFontName = "Consolas";

            g_fontUi = CreateFontA(S(15), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, "Segoe UI");
            g_fontBold = CreateFontA(S(15), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, "Segoe UI");
            g_fontSmall = CreateFontA(S(13), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, "Segoe UI");
            g_fontCode = CreateFontA(S(17), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, g_codeFontName.c_str());

            auto mkOwnerBtn = [&](const char* txt, int id) {
                HWND b = CreateWindowA("BUTTON", txt, WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                    0, 0, 60, 26, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), nullptr, nullptr);
                attachHoverProc(b);
                return b;
            };

            // Topbar
            g_btnPalette = mkOwnerBtn("Search commands or files...", ID_BTN_PALETTE);
            g_btnRun     = mkOwnerBtn("Run", ID_BTN_RUN);
            g_btnBuild   = mkOwnerBtn("Build", ID_BTN_BUILD);
            g_btnDebug   = mkOwnerBtn("Debug", ID_BTN_DEBUG);
            g_btnStep    = mkOwnerBtn("Step", ID_BTN_STEP);
            g_btnCont    = mkOwnerBtn("Continue", ID_BTN_CONT);
            g_btnStop    = mkOwnerBtn("Stop", ID_BTN_STOP);
            g_btnOpt     = mkOwnerBtn("-O2 Opt", ID_BTN_OPT);
            g_btnCheat   = mkOwnerBtn("Cheat Sheet", ID_BTN_CHEATSHEET);
            g_btnOpen    = mkOwnerBtn("Open", ID_BTN_OPEN);
            g_btnSave    = mkOwnerBtn("Save", ID_BTN_SAVE);

            // Activity Rail
            g_railBtns[0] = mkOwnerBtn("Files", ID_RAIL_FILES);
            g_railBtns[1] = mkOwnerBtn("Outline", ID_RAIL_OUTLINE);
            g_railBtns[2] = mkOwnerBtn("Snippets", ID_RAIL_SNIPPETS);

            // Sidebar
            g_lblSideHdr = CreateWindowA("STATIC", "  WORKSPACE", WS_CHILD | WS_VISIBLE | SS_CENTERIMAGE,
                0, 0, 100, 32, hwnd, nullptr, nullptr, nullptr);
            SendMessageA(g_lblSideHdr, WM_SETFONT, reinterpret_cast<WPARAM>(g_fontSmall), TRUE);

            g_btnNewTab = mkOwnerBtn("+", ID_BTN_NEW_TAB);

            g_lblSideSub1 = CreateWindowA("STATIC", "  EXAMPLES", WS_CHILD | WS_VISIBLE | SS_CENTERIMAGE,
                0, 0, 100, 22, hwnd, nullptr, nullptr, nullptr);
            SendMessageA(g_lblSideSub1, WM_SETFONT, reinterpret_cast<WPARAM>(g_fontSmall), TRUE);

            g_hwndSideList = CreateWindowExA(0, "LISTBOX", "",
                WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_NOTIFY | LBS_OWNERDRAWFIXED | LBS_HASSTRINGS | LBS_NOINTEGRALHEIGHT,
                0, 0, 200, 200, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_SIDE_LIST)), nullptr, nullptr);
            SendMessageA(g_hwndSideList, WM_SETFONT, reinterpret_cast<WPARAM>(g_fontUi), TRUE);
            SendMessageA(g_hwndSideList, LB_SETITEMHEIGHT, 0, S(28));
            g_origListProc = reinterpret_cast<WNDPROC>(
                SetWindowLongPtrA(g_hwndSideList, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(SideListHoverProc)));

            g_lblSideSub2 = CreateWindowA("STATIC", "  QUICK SNIPPETS", WS_CHILD | WS_VISIBLE | SS_CENTERIMAGE,
                0, 0, 100, 22, hwnd, nullptr, nullptr, nullptr);
            SendMessageA(g_lblSideSub2, WM_SETFONT, reinterpret_cast<WPARAM>(g_fontSmall), TRUE);

            const char* chipLabels[6] = {"main()", "class", "for", "switch", "array", "func"};
            for (int i = 0; i < 6; ++i) {
                g_chipBtns[i] = mkOwnerBtn(chipLabels[i], ID_CHIP_BASE + i);
            }

            // Editor Tabs
            for (int i = 0; i < 8; ++i) {
                g_edTabBtns[i] = mkOwnerBtn("main.cpp", ID_ED_TAB_BASE + i);
                ShowWindow(g_edTabBtns[i], SW_HIDE);
            }

            // Gutter (owner-drawn) + RichEdit
            g_hwndGutter = CreateWindowA("STATIC", "",
                WS_CHILD | WS_VISIBLE | SS_OWNERDRAW | SS_NOTIFY,
                0, 0, 56, 300, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_GUTTER)), nullptr, nullptr);

            const char* richClass = "RICHEDIT50W";
            if (!LoadLibraryA("Msftedit.dll")) {
                LoadLibraryA("Riched20.dll");
                richClass = "RichEdit20A";
            }

            g_hwndEditor = CreateWindowExA(0, richClass, "",
                WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_HSCROLL |
                ES_MULTILINE | ES_AUTOVSCROLL | ES_AUTOHSCROLL | ES_WANTRETURN,
                0, 0, 500, 400, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_EDITOR)), nullptr, nullptr);
            SendMessageA(g_hwndEditor, WM_SETFONT, reinterpret_cast<WPARAM>(g_fontCode), TRUE);
            SendMessageA(g_hwndEditor, EM_EXLIMITTEXT, 0, 1048576);
            SendMessageA(g_hwndEditor, EM_SETBKGNDCOLOR, 0, COL_BG_VOID);
            SendMessageA(g_hwndEditor, EM_SETMARGINS, EC_LEFTMARGIN, MAKELPARAM(S(10), 0));
            SendMessageA(g_hwndEditor, EM_SETEVENTMASK, 0, ENM_CHANGE | ENM_SCROLL | ENM_SELCHANGE);

            g_lblStdinTag = CreateWindowA("STATIC", "STDIN", WS_CHILD | WS_VISIBLE | SS_CENTER | SS_CENTERIMAGE,
                0, 0, 48, 22, hwnd, nullptr, nullptr, nullptr);
            SendMessageA(g_lblStdinTag, WM_SETFONT, reinterpret_cast<WPARAM>(g_fontSmall), TRUE);

            g_hwndStdin = CreateWindowExA(0, "EDIT", "",
                WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
                0, 0, 300, 22, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_STDIN_EDIT)), nullptr, nullptr);
            SendMessageA(g_hwndStdin, WM_SETFONT, reinterpret_cast<WPARAM>(g_fontCode), TRUE);
            SendMessageW(g_hwndStdin, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(L"Program input (optional)..."));
            g_origStdinProc = reinterpret_cast<WNDPROC>(
                SetWindowLongPtrA(g_hwndStdin, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(StdinPlaceholderProc)));

            // Right Inspector Column
            g_hwndPipeBar = CreateWindowA("STATIC", "", WS_CHILD | WS_VISIBLE | SS_OWNERDRAW,
                0, 0, 400, 34, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_PIPE_BAR)), nullptr, nullptr);

            const char* inspNames[8] = {
                "Terminal", "Problems (0)", "CFG & IR", "x86-64",
                "AST", "Symbols", "Optimizer", "Debug"
            };
            for (int i = 0; i < 8; ++i) {
                g_inspTabBtns[i] = mkOwnerBtn(inspNames[i], ID_INSP_TAB_BASE + i);
            }

            g_lblPaneBar = CreateWindowA("STATIC", "  Terminal Output", WS_CHILD | WS_VISIBLE | SS_CENTERIMAGE,
                0, 0, 200, 32, hwnd, nullptr, nullptr, nullptr);
            SendMessageA(g_lblPaneBar, WM_SETFONT, reinterpret_cast<WPARAM>(g_fontSmall), TRUE);

            g_btnBpQuick   = mkOwnerBtn("BP (F8)", ID_BTN_BP);
            g_btnClearTerm = mkOwnerBtn("Clear", ID_BTN_CLEAR_TERM);

            g_hwndCfgGraph = CreateWindowA("STATIC", "", WS_CHILD | SS_OWNERDRAW,
                0, 0, 400, 140, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_CFG_GRAPH)), nullptr, nullptr);

            g_hwndOutput = CreateWindowExA(0, richClass, "",
                WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_HSCROLL |
                ES_MULTILINE | ES_AUTOVSCROLL | ES_AUTOHSCROLL | ES_READONLY,
                0, 0, 400, 400, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_OUTPUT)), nullptr, nullptr);
            SendMessageA(g_hwndOutput, WM_SETFONT, reinterpret_cast<WPARAM>(g_fontCode), TRUE);
            SendMessageA(g_hwndOutput, EM_EXLIMITTEXT, 0, 1048576);
            SendMessageA(g_hwndOutput, EM_SETBKGNDCOLOR, 0, COL_BG_VOID);
            SendMessageA(g_hwndOutput, EM_SETMARGINS, EC_LEFTMARGIN, MAKELPARAM(S(10), 0));
            SendMessageA(g_hwndOutput, EM_HIDESELECTION, TRUE, 0);

            g_hwndExitBadge = CreateWindowA("STATIC", "", WS_CHILD | SS_OWNERDRAW,
                0, 0, 400, 34, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_EXIT_BADGE)), nullptr, nullptr);

            g_hwndStatusBar = CreateWindowA("STATIC", "", WS_CHILD | WS_VISIBLE | SS_OWNERDRAW,
                0, 0, 800, 28, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_STATUS_BAR)), nullptr, nullptr);

            // Windows 10/11 Dark Mode Title Bar (#0C0C0F) & Dark Scrollbars
            if (HMODULE hDwm = LoadLibraryA("dwmapi.dll")) {
                typedef HRESULT (WINAPI *PFN_DwmSet)(HWND, DWORD, LPCVOID, DWORD);
                auto pfn = reinterpret_cast<PFN_DwmSet>(GetProcAddress(hDwm, "DwmSetWindowAttribute"));
                if (pfn) {
                    BOOL dark = TRUE;
                    pfn(hwnd, 20, &dark, sizeof(dark)); // DWMWA_USE_IMMERSIVE_DARK_MODE
                    COLORREF capCol = COL_BG_BASE;
                    pfn(hwnd, 35, &capCol, sizeof(capCol)); // DWMWA_CAPTION_COLOR
                }
            }
            if (HMODULE hUx = LoadLibraryA("uxtheme.dll")) {
                typedef HRESULT (WINAPI *PFN_Theme)(HWND, LPCWSTR, LPCWSTR);
                auto pfn = reinterpret_cast<PFN_Theme>(GetProcAddress(hUx, "SetWindowTheme"));
                if (pfn) {
                    pfn(g_hwndEditor, L"DarkMode_Explorer", nullptr);
                    pfn(g_hwndOutput, L"DarkMode_Explorer", nullptr);
                    pfn(g_hwndSideList, L"DarkMode_Explorer", nullptr);
                }
            }

            bool openedCmdFile = false;
            if (!g_startupFilePath.empty()) {
                std::ifstream fin(g_startupFilePath, std::ios::binary);
                if (fin) {
                    std::ostringstream ss;
                    ss << fin.rdbuf();
                    g_tabs.push_back(EditorTab{basenameOf(g_startupFilePath), g_startupFilePath,
                                               normalizeCrLf(ss.str()), "", {}, false});
                    openedCmdFile = true;
                }
            }
            if (!openedCmdFile) {
                g_tabs.push_back(EditorTab{"main.cpp", "", SNIPPETS[0].code, "", {}, false});
            }
            g_activeEdTab = 0;
            loadActiveTabIntoUi();
            doRunOrBuild(openedCmdFile);
            if (openedCmdFile) g_statusMsg = "Opened " + basenameOf(g_startupFilePath);
            return 0;
        }

        case WM_MEASUREITEM: {
            MEASUREITEMSTRUCT* mis = reinterpret_cast<MEASUREITEMSTRUCT*>(lParam);
            if (mis->CtlID == ID_SIDE_LIST) {
                mis->itemHeight = static_cast<UINT>(S(28));
                return TRUE;
            }
            break;
        }

        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            RECT rc;
            GetClientRect(hwnd, &rc);
            int w = rc.right - rc.left;
            int h = rc.bottom - rc.top;
            FillRect(hdc, &rc, g_brBase);

            Gdiplus::Graphics g(hdc);
            g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
            g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);

            const int topbarH = S(42);
            const int statusH = S(28);
            const int railW = S(44);
            const int sideW = S(224);
            const int stdinH = S(34);

            // Rail background (#0A0A0D)
            Gdiplus::SolidBrush railBr(gpCol(COL_BG_RAIL));
            g.FillRectangle(&railBr, 0, topbarH, railW, h - topbarH - statusH);

            // STDIN surface strip (#121216)
            int edColW = g_rectSplit.left - (railW + 1 + sideW);
            int stdinY = h - statusH - stdinH;
            if (edColW > 0) {
                Gdiplus::SolidBrush stdBr(gpCol(COL_BG_SURFACE));
                g.FillRectangle(&stdBr, railW + 1 + sideW, stdinY, edColW, stdinH);
                // STDIN pill badge background
                fillRoundedRect(g, static_cast<Gdiplus::REAL>(railW + 1 + sideW + S(8)),
                                static_cast<Gdiplus::REAL>(stdinY + S(6)),
                                static_cast<Gdiplus::REAL>(S(52)), static_cast<Gdiplus::REAL>(S(22)),
                                5.0f, gpCol(COL_BG_PILL), gpCol(COL_BORDER_STR), 1.0f);
            }

            // Structural 1px borders
            Gdiplus::Pen bpen(gpCol(COL_BORDER), 1.0f);
            g.DrawLine(&bpen, 0, topbarH - 1, w, topbarH - 1);
            g.DrawLine(&bpen, railW, topbarH, railW, h - statusH);
            g.DrawLine(&bpen, railW + 1 + sideW, topbarH, railW + 1 + sideW, h - statusH);
            g.DrawLine(&bpen, static_cast<int>(g_rectSplit.left), static_cast<int>(g_rectSplit.top),
                       static_cast<int>(g_rectSplit.left), static_cast<int>(g_rectSplit.bottom));
            g.DrawLine(&bpen, static_cast<int>(g_rectSplit.right - 1), static_cast<int>(g_rectSplit.top),
                       static_cast<int>(g_rectSplit.right - 1), static_cast<int>(g_rectSplit.bottom));
            if (edColW > 0) {
                g.DrawLine(&bpen, railW + 1 + sideW, stdinY, g_rectSplit.left, stdinY);
            }

            // Subtle 1px toolbar group dividers
            auto drawTopSep = [&](HWND leftBtn) {
                if (!leftBtn) return;
                RECT brc; GetWindowRect(leftBtn, &brc);
                MapWindowPoints(HWND_DESKTOP, hwnd, reinterpret_cast<LPPOINT>(&brc), 2);
                g.DrawLine(&bpen, static_cast<int>(brc.left - S(8)), S(10), static_cast<int>(brc.left - S(8)), S(32));
            };
            drawTopSep(g_btnOpt);
            drawTopSep(g_btnCheat);

            // Brand header: vector terminal icon + "Zaincompiler" + "cc 2.0" pill
            fillRoundedRect(g, static_cast<Gdiplus::REAL>(S(12)), static_cast<Gdiplus::REAL>(S(11)),
                            static_cast<Gdiplus::REAL>(S(20)), static_cast<Gdiplus::REAL>(S(20)),
                            5.0f, gpCol(COL_BG_SURFACE), gpCol(COL_BORDER_STR), 1.0f);
            Gdiplus::Pen icoPen(gpCol(COL_ACCENT), 1.4f);
            g.DrawLine(&icoPen, S(17), S(18), S(21), S(21));
            g.DrawLine(&icoPen, S(21), S(21), S(17), S(24));
            g.DrawLine(&icoPen, S(23), S(24), S(27), S(24));

            SetBkMode(hdc, TRANSPARENT);
            HFONT oldF = reinterpret_cast<HFONT>(SelectObject(hdc, g_fontBold));
            SetTextColor(hdc, COL_TEXT_MAIN);
            RECT br = {S(38), 0, S(132), topbarH};
            DrawTextA(hdc, "Zaincompiler", -1, &br, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

            fillRoundedRect(g, static_cast<Gdiplus::REAL>(S(130)), static_cast<Gdiplus::REAL>(S(12)),
                            static_cast<Gdiplus::REAL>(S(46)), static_cast<Gdiplus::REAL>(S(18)),
                            9.0f, gpCol(COL_BG_SURFACE), gpCol(COL_BORDER_STR), 1.0f);
            SelectObject(hdc, g_fontSmall);
            SetTextColor(hdc, COL_TEXT_SUB);
            RECT vr = {S(130), S(12), S(176), S(30)};
            DrawTextA(hdc, "cc 2.0", -1, &vr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            SelectObject(hdc, oldF);

            EndPaint(hwnd, &ps);
            return 0;
        }

        case WM_DRAWITEM: {
            DRAWITEMSTRUCT* dis = reinterpret_cast<DRAWITEMSTRUCT*>(lParam);
            if (dis->CtlID == ID_SIDE_LIST) {
                drawSidebarItem(dis);
                return TRUE;
            }
            if (dis->CtlID == ID_PIPE_BAR) {
                drawPipelineBar(dis->hDC, dis->rcItem);
                return TRUE;
            }
            if (dis->CtlID == ID_STATUS_BAR) {
                drawStatusBar(dis->hDC, dis->rcItem);
                return TRUE;
            }
            if (dis->CtlID == ID_GUTTER) {
                drawOwnerGutter(dis->hDC, dis->rcItem);
                return TRUE;
            }
            if (dis->CtlID == ID_CFG_GRAPH) {
                drawCfgGraphPanel(dis->hDC, dis->rcItem);
                return TRUE;
            }
            if (dis->CtlID == ID_EXIT_BADGE) {
                drawExitBadgeBar(dis->hDC, dis->rcItem);
                return TRUE;
            }
            if (dis->CtlType == ODT_BUTTON) {
                drawOwnerButton(dis);
                return TRUE;
            }
            break;
        }

        case WM_CTLCOLORSTATIC: {
            HDC hdc = reinterpret_cast<HDC>(wParam);
            HWND ctrl = reinterpret_cast<HWND>(lParam);
            if (ctrl == g_lblStdinTag) {
                SetTextColor(hdc, COL_TEXT_SUB);
                SetBkColor(hdc, COL_BG_PILL);
                return reinterpret_cast<LRESULT>(g_brSurface);
            }
            if (ctrl == g_lblSideHdr || ctrl == g_lblSideSub1 || ctrl == g_lblSideSub2 || ctrl == g_lblPaneBar) {
                SetTextColor(hdc, COL_TEXT_DIM);
                SetBkColor(hdc, COL_BG_BASE);
                return reinterpret_cast<LRESULT>(g_brBase);
            }
            SetTextColor(hdc, COL_TEXT_SUB);
            SetBkColor(hdc, COL_BG_BASE);
            return reinterpret_cast<LRESULT>(g_brBase);
        }

        case WM_CTLCOLORLISTBOX:
        case WM_CTLCOLOREDIT: {
            HDC hdc = reinterpret_cast<HDC>(wParam);
            HWND ctrl = reinterpret_cast<HWND>(lParam);
            if (ctrl == g_hwndSideList) {
                SetTextColor(hdc, COL_TEXT_SUB);
                SetBkColor(hdc, COL_BG_BASE);
                return reinterpret_cast<LRESULT>(g_brBase);
            }
            if (ctrl == g_hwndStdin) {
                SetTextColor(hdc, COL_TEXT_MAIN);
                SetBkColor(hdc, COL_BG_SURFACE);
                return reinterpret_cast<LRESULT>(g_brSurface);
            }
            SetTextColor(hdc, COL_TEXT_MAIN);
            SetBkColor(hdc, COL_BG_VOID);
            return reinterpret_cast<LRESULT>(g_brVoid);
        }

        case WM_NOTIFY: {
            NMHDR* nm = reinterpret_cast<NMHDR*>(lParam);
            if (nm->idFrom == ID_EDITOR && nm->code == EN_SELCHANGE) {
                updateCurrentLineHighlight();
                if (g_hwndStatusBar) InvalidateRect(g_hwndStatusBar, nullptr, FALSE);
            }
            return 0;
        }

        case WM_SIZE:
            layoutControls(LOWORD(lParam), HIWORD(lParam));
            InvalidateRect(hwnd, nullptr, FALSE);
            if (g_hwndStatusBar) InvalidateRect(g_hwndStatusBar, nullptr, FALSE);
            return 0;

        case WM_SETCURSOR: {
            if (LOWORD(lParam) == HTCLIENT) {
                POINT pt; GetCursorPos(&pt); ScreenToClient(hwnd, &pt);
                if (PtInRect(&g_rectSplit, pt)) {
                    SetCursor(LoadCursor(nullptr, IDC_SIZEWE));
                    return TRUE;
                }
            }
            break;
        }

        case WM_LBUTTONDOWN: {
            POINT pt = {static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam))};
            if (PtInRect(&g_rectSplit, pt)) {
                g_draggingSplit = true;
                SetCapture(hwnd);
                return 0;
            }
            break;
        }

        case WM_MOUSEMOVE: {
            if (g_draggingSplit) {
                RECT rc; GetClientRect(hwnd, &rc);
                int w = rc.right - rc.left;
                int h = rc.bottom - rc.top;
                int mx = static_cast<short>(LOWORD(lParam));
                int workX = S(44) + 1 + S(224);
                int workW = w - workX - S(5);
                if (workW > 0) {
                    g_splitRatio = std::max(0.28, std::min(0.72, static_cast<double>(mx - workX) / workW));
                }
                layoutControls(w, h);
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            break;
        }

        case WM_LBUTTONUP:
            if (g_draggingSplit) {
                g_draggingSplit = false;
                ReleaseCapture();
                return 0;
            }
            break;

        case WM_TIMER:
            if (wParam == TIMER_SYNTAX) {
                KillTimer(hwnd, TIMER_SYNTAX);
                g_errorLine = -1;
                applySyntaxHighlighting();
            }
            return 0;

        case WM_COMMAND: {
            int id = LOWORD(wParam);
            int code = HIWORD(wParam);
            if (id == ID_EDITOR && code == EN_CHANGE && !g_isHighlighting) {
                if (!curTab().dirty) {
                    curTab().dirty = true;
                    refreshAllChrome();
                }
                SetTimer(hwnd, TIMER_SYNTAX, 220, nullptr);
                return 0;
            }
            if (id == ID_GUTTER && code == STN_CLICKED) {
                POINT pt; GetCursorPos(&pt); ScreenToClient(g_hwndGutter, &pt);
                HDC hdc = GetDC(g_hwndEditor);
                HFONT oldF = reinterpret_cast<HFONT>(SelectObject(hdc, g_fontCode));
                TEXTMETRICA tm = {}; GetTextMetricsA(hdc, &tm);
                SelectObject(hdc, oldF); ReleaseDC(g_hwndEditor, hdc);
                int lineH = std::max(16, static_cast<int>(tm.tmHeight));
                int firstLine = static_cast<int>(SendMessageA(g_hwndEditor, EM_GETFIRSTVISIBLELINE, 0, 0));
                int clickedLine = firstLine + std::max(0, static_cast<int>((pt.y - S(2)) / lineH)) + 1;
                int totalLines = static_cast<int>(SendMessageA(g_hwndEditor, EM_GETLINECOUNT, 0, 0));
                if (clickedLine >= 1 && clickedLine <= totalLines) {
                    auto& bps = curTab().breakpoints;
                    if (bps.count(clickedLine)) {
                        bps.erase(clickedLine);
                        g_statusMsg = "Breakpoint removed at line " + std::to_string(clickedLine);
                    } else {
                        bps.insert(clickedLine);
                        g_statusMsg = "Breakpoint set at line " + std::to_string(clickedLine);
                    }
                    updateGutter();
                    refreshAllChrome();
                }
                return 0;
            }
            if (id == ID_EDITOR && code == EN_VSCROLL && g_hwndGutter) {
                InvalidateRect(g_hwndGutter, nullptr, FALSE);
                return 0;
            }
            if (id == ID_SIDE_LIST && (code == LBN_DBLCLK || code == LBN_SELCHANGE)) {
                int sel = static_cast<int>(SendMessageA(g_hwndSideList, LB_GETCURSEL, 0, 0));
                if (sel >= 0 && sel < static_cast<int>(g_sideActions.size())) {
                    const auto& act = g_sideActions[static_cast<size_t>(sel)];
                    if (act.exampleIdx >= 0 && code == LBN_DBLCLK) openExampleInTab(act.exampleIdx);
                    else if (act.jumpLine > 0) jumpToEditorLine(act.jumpLine);
                    else if (act.snippetIdx >= 0 && code == LBN_DBLCLK) insertSnippetIndex(act.snippetIdx);
                }
                return 0;
            }
            if (id >= ID_RAIL_FILES && id <= ID_RAIL_SNIPPETS) {
                g_sideView = id - ID_RAIL_FILES;
                refreshSidebarList();
                refreshAllChrome();
                return 0;
            }
            if (id >= ID_CHIP_BASE && id < ID_CHIP_BASE + 6) {
                insertSnippetIndex(id - ID_CHIP_BASE);
                return 0;
            }
            if (id >= ID_ED_TAB_BASE && id < ID_ED_TAB_BASE + 8) {
                int tIdx = id - ID_ED_TAB_BASE;
                if (tIdx < static_cast<int>(g_tabs.size()) && tIdx != g_activeEdTab) {
                    syncActiveTabFromUi();
                    g_session.stopDebug();
                    g_activeEdTab = tIdx;
                    loadActiveTabIntoUi();
                }
                return 0;
            }
            if (id >= ID_INSP_TAB_BASE && id < ID_INSP_TAB_BASE + 8) {
                g_activeInspTab = id - ID_INSP_TAB_BASE;
                showActiveInspTab();
                return 0;
            }
            switch (id) {
                case ID_BTN_PALETTE:    showCommandPalette(); break;
                case ID_BTN_RUN:        doRunOrBuild(false); break;
                case ID_BTN_BUILD:      doRunOrBuild(true); break;
                case ID_BTN_DEBUG:      doDebugStartOrContinue(); break;
                case ID_BTN_CONT:       doDebugStartOrContinue(); break;
                case ID_BTN_STEP:       doDebugStep(); break;
                case ID_BTN_STOP:       doStopDebug(); break;
                case ID_BTN_BP:         toggleBreakpointAtCursor(); break;
                case ID_BTN_OPT:        g_optO2 = !g_optO2; refreshAllChrome(); break;
                case ID_BTN_CHEATSHEET: showCheatSheet(); break;
                case ID_BTN_OPEN:       doOpenFile(); break;
                case ID_BTN_SAVE:       doSaveFile(); break;
                case ID_BTN_NEW_TAB:    createNewTab(); break;
                case ID_BTN_CLEAR_TERM:
                    switch (g_activeInspTab) {
                        case 0:
                            g_artifacts.terminalText.clear();
                            g_artifacts.compiledOk = false;
                            break;
                        case 1: g_artifacts.problemsText.clear(); break;
                        case 2: g_artifacts.cfgIrText.clear(); g_artifacts.cfgGraphs.clear(); break;
                        case 3: g_artifacts.asmText.clear(); break;
                        case 4: g_artifacts.astText.clear(); break;
                        case 5: g_artifacts.symbolsText.clear(); break;
                        case 6: g_artifacts.optText.clear(); break;
                        case 7: g_artifacts.debugText.clear(); break;
                    }
                    g_statusMsg = "Cleared output";
                    showActiveInspTab();
                    break;
            }
            return 0;
        }

        case WM_CLOSE: {
            bool anyDirty = false;
            for (const auto& t : g_tabs) {
                if (t.dirty) { anyDirty = true; break; }
            }
            if (anyDirty) {
                if (MessageBoxA(hwnd,
                        "You have unsaved changes. Exit Zaincompiler without saving?",
                        "Unsaved Changes", MB_YESNO | MB_ICONWARNING) != IDYES) {
                    return 0;
                }
            }
            DestroyWindow(hwnd);
            return 0;
        }

        case WM_DESTROY:
            saveUserSettings();
            if (g_fontUi) DeleteObject(g_fontUi);
            if (g_fontBold) DeleteObject(g_fontBold);
            if (g_fontSmall) DeleteObject(g_fontSmall);
            if (g_fontCode) DeleteObject(g_fontCode);
            if (g_brVoid) DeleteObject(g_brVoid);
            if (g_brRail) DeleteObject(g_brRail);
            if (g_brBase) DeleteObject(g_brBase);
            if (g_brSurface) DeleteObject(g_brSurface);
            if (g_brBorder) DeleteObject(g_brBorder);
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcA(hwnd, msg, wParam, lParam);
}

} // namespace

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE, LPSTR lpCmdLine, int nCmdShow) {
    if (lpCmdLine) {
        std::string arg(lpCmdLine);
        while (!arg.empty() && (arg.front() == ' ' || arg.front() == '\t')) arg.erase(arg.begin());
        while (!arg.empty() && (arg.back() == ' ' || arg.back() == '\t' || arg.back() == '\r' || arg.back() == '\n')) arg.pop_back();
        if (arg.size() >= 2 && arg.front() == '"' && arg.back() == '"') {
            arg = arg.substr(1, arg.size() - 2);
        }
        if (!arg.empty()) g_startupFilePath = arg;
    }
    loadUserSettings();
    // Enable Per-Monitor DPI Awareness dynamically if supported
    if (HMODULE hUser32 = GetModuleHandleA("user32.dll")) {
        typedef BOOL (WINAPI *PFN_DpiCtx)(HANDLE);
        auto pDpiCtx = reinterpret_cast<PFN_DpiCtx>(GetProcAddress(hUser32, "SetProcessDpiAwarenessContext"));
        if (!pDpiCtx || !pDpiCtx(reinterpret_cast<HANDLE>(-4))) {
            typedef BOOL (WINAPI *PFN_DpiAware)();
            auto pDpiAware = reinterpret_cast<PFN_DpiAware>(GetProcAddress(hUser32, "SetProcessDPIAware"));
            if (pDpiAware) pDpiAware();
        }
    }

    // Initialize GDI+
    Gdiplus::GdiplusStartupInput gdiplusStartupInput;
    ULONG_PTR gdiplusToken = 0;
    Gdiplus::GdiplusStartup(&gdiplusToken, &gdiplusStartupInput, nullptr);

    INITCOMMONCONTROLSEX icc = {sizeof(icc), ICC_WIN95_CLASSES};
    InitCommonControlsEx(&icc);

    HICON hAppIconBig = reinterpret_cast<HICON>(LoadImageA(
        hInstance, MAKEINTRESOURCEA(101), IMAGE_ICON, 32, 32, LR_DEFAULTCOLOR));
    HICON hAppIconSmall = reinterpret_cast<HICON>(LoadImageA(
        hInstance, MAKEINTRESOURCEA(101), IMAGE_ICON, 16, 16, LR_DEFAULTCOLOR));
    if (!hAppIconBig) hAppIconBig = LoadIcon(nullptr, IDI_APPLICATION);
    if (!hAppIconSmall) hAppIconSmall = hAppIconBig;

    WNDCLASSA wc = {};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = "ZaincompilerWin32Class";
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hIcon = hAppIconBig;
    wc.hbrBackground = CreateSolidBrush(COL_BG_BASE);

    if (!RegisterClassA(&wc)) {
        MessageBoxA(nullptr, "Failed to register window class.", "Error", MB_ICONERROR);
        Gdiplus::GdiplusShutdown(gdiplusToken);
        return 1;
    }

    RECT wa = {0, 0, 1280, 720};
    SystemParametersInfoA(SPI_GETWORKAREA, 0, &wa, 0);
    int availW = static_cast<int>(wa.right - wa.left);
    int availH = static_cast<int>(wa.bottom - wa.top);
    int initW = std::min(1320, std::max(800, availW - 12));
    int initH = std::min(780, std::max(560, availH - 8));
    int initX = static_cast<int>(wa.left) + std::max(0, (availW - initW) / 2);
    int initY = static_cast<int>(wa.top) + std::max(0, (availH - initH) / 2);

    g_hwndMain = CreateWindowExA(
        0, "ZaincompilerWin32Class",
        "Zaincompiler - Modern C++ Compiler & Workbench",
        WS_OVERLAPPEDWINDOW,
        initX, initY, initW, initH,
        nullptr, nullptr, hInstance, nullptr
    );

    if (!g_hwndMain) {
        MessageBoxA(nullptr, "Failed to create window.", "Error", MB_ICONERROR);
        Gdiplus::GdiplusShutdown(gdiplusToken);
        return 1;
    }

    SendMessageA(g_hwndMain, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(hAppIconBig));
    SendMessageA(g_hwndMain, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(hAppIconSmall));

    ShowWindow(g_hwndMain, nCmdShow);
    UpdateWindow(g_hwndMain);

    MSG msg = {};
    while (GetMessageA(&msg, nullptr, 0, 0)) {
        if (msg.message == WM_KEYDOWN) {
            if (msg.wParam == VK_RETURN && GetFocus() == g_hwndEditor) {
                handleEditorEnterKey();
                continue;
            }
            if (msg.wParam == VK_TAB && GetFocus() == g_hwndEditor) {
                SendMessageA(g_hwndEditor, EM_REPLACESEL, TRUE, reinterpret_cast<LPARAM>("    "));
                continue;
            }
            if (msg.wParam == VK_F1)  { showCheatSheet(); continue; }
            if (msg.wParam == VK_F5)  { doDebugStartOrContinue(); continue; }
            if (msg.wParam == VK_F7)  { doRunOrBuild(true); continue; }
            if (msg.wParam == VK_F8)  { toggleBreakpointAtCursor(); continue; }
            if (msg.wParam == VK_F9)  { doRunOrBuild(false); continue; }
            if (msg.wParam == VK_F10) { doDebugStartOrContinue(); continue; }
            if (msg.wParam == VK_F11) { doDebugStep(); continue; }
            if ((GetKeyState(VK_CONTROL) & 0x8000) != 0) {
                if (msg.wParam == 'K') { showCommandPalette(); continue; }
                if (msg.wParam == 'S') { doSaveFile(); continue; }
                if (msg.wParam == 'O') { doOpenFile(); continue; }
                if (msg.wParam == 'N') { createNewTab(); continue; }
                if (msg.wParam == 'W') { closeCurrentTab(); continue; }
            }
        }
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }

    Gdiplus::GdiplusShutdown(gdiplusToken);
    return static_cast<int>(msg.wParam);
}
