# Zaincompiler (`cc 2.0`) — C++ Compiler, CFG/x86-64 Backend, Stack VM & Win32 Studio IDE

A complete multi-pass **C++ subset compiler**, **Basic-Block CFG + Intel x86-64 Assembly emitter**, **`-O2` optimizer**, **breakpoint-capable Stack VM**, **auto-routed ISO C++20/23 backend**, and dark-mode **Win32 Studio IDE** for Windows 10/11.

---

## Screenshots

### Zaincompiler Studio IDE (Dark Carbon UI, Pipeline Stepper & Live Terminal)
![Zaincompiler Studio IDE](docs/screenshots/ide-studio.png)

### Visual Control-Flow Graph & Basic-Block IR Inspector
![Zaincompiler CFG and IR Inspector](docs/screenshots/ide-cfg.png)

### Interactive Reference & Cheat Sheet (`F1`)
![Zaincompiler Cheat Sheet UI](docs/screenshots/ide-cheatsheet.png)

---

## Installation (Windows Setup Installer)

Install **Zaincompiler** using the official Windows Setup installer included in this repository:

- **Direct 1-Click Download**: [**Download `Zaincompiler_Setup_v2.0.exe` (Windows Installer)**](https://github.com/zainshahg0005-ui/compiler-constructor/raw/main/final_compiler/Zaincompiler_Setup_v2.0.exe)
  - *(If you open [`final_compiler/Zaincompiler_Setup_v2.0.exe`](final_compiler/Zaincompiler_Setup_v2.0.exe) in GitHub's file viewer and see "can't show files that are this big right now", click **View raw** or the **Download** button — GitHub shows that message because `.exe` files are binary and cannot be previewed as text.)*

What the Setup installer includes:
- **Zaincompiler Studio IDE** (`minicpp_ide.exe`) & **CLI Compiler** (`minicpp.exe`)
- Built-in example programs (`examples\`, including `oop_demo.mc` and `modern_cpp23_suite.cpp`)
- Start Menu shortcuts, optional Desktop shortcut, optional user `PATH` integration, and optional `.mc` / `.cpp` file associations
- Standard Windows Apps uninstaller (works with or without Administrator privileges)

---

## If Your Browser or Windows Shows a Security Popup

Because `Zaincompiler_Setup_v2.0.exe` is an independent open-source build without a paid commercial Authenticode certificate (and newly uploaded to GitHub), Microsoft Edge/Chrome and Windows Defender SmartScreen may show a warning until it accumulates download reputation.

### Step A — If Edge Says `"isn't commonly downloaded"`

![Edge Download SmartScreen Popup](docs/screenshots/edge-download-warning.png)

1. Hover over `Zaincompiler_Setup_v2.0.exe` in the **Downloads** popup in Microsoft Edge and click the **`...` (More actions)** menu (or open `Ctrl+J` -> Downloads).
2. Click **Keep**.
3. Click **Show more** -> **Keep anyway** to save the installer. *(In Google Chrome: open `chrome://downloads` and click **Keep** -> **Keep anyway**.)*

### Step B — If Windows Shows `"Windows protected your PC"`

![Windows Defender SmartScreen Popup](docs/screenshots/smartscreen-warning.jpg)

1. **Click `More info`** (top-left link right under *"Running this app might put your PC at risk."* in the screenshot above).
2. **Verify the details** shown by Windows (`App: Zaincompiler_Setup_v2.0.exe`), then click **`Run anyway`** at the bottom right.
3. **Complete the Zaincompiler Setup Wizard**:
   - Click **Next** on the Welcome screen.
   - Review and accept the **MIT License** agreement and Third-Party Notices.
   - Choose your install folder (per-user or All Users) and optional tasks (**Desktop shortcut**, **Add CLI to user PATH**, **Associate `.mc` files**).
   - Click **Install**, then click **Finish** to launch **Zaincompiler Studio**.

> **Optional Full ISO C++20/23 STL Support (`<vector>`, `<ranges>`, `<thread>`, `std::format`)**:  
> Built-in Mini-C++ programs run offline right after setup with zero extra tools. To also run full C++20/23 STL code on a fresh PC without `g++` or `clang++`, run **Setup C++20-23 Toolchain (Optional)** from your Start Menu after installing.

---

## Compiler & IDE Features

- **Preprocessor**: `#define` object-like macro expansion and `#include` tracking.
- **Built-in Language & OOP**: `int`, `double`, `bool`, `string`, `void`, arrays (`int arr[] = {1, 2, 3};`, `.size()`), `class` (`public`/`private`, single inheritance, constructors, `this->`, method overriding), `if`/`else`, `while`, `do-while`, `for`, `switch`/`case`/`default`, `break`/`continue`, ternary `?:`, default arguments, `cout << ... << endl`, `cin >> ...`, and `print(...)`.
- **Auto-Routed ISO C++20/23 Mode**: Automatically routes programs using STL headers (`<vector>`, `<ranges>`, `<thread>`, `<filesystem>`, `std::cout`, templates, concepts, `consteval`, etc.) to an installed `g++`/`clang++` (`-std=c++23`) with timeout protection.
- **Caret Diagnostics & Warnings**: Caret error reporting (`[E0101]`..`[E0408]`, `--> line:col`, `^~~~`, `= help:`) and static warnings (`W0101` unused variable, `W0102` unreachable code, `W0103` shadowing, `W0104` static div/mod by zero).
- **`-O2` Optimizer**: AST constant folding, algebraic simplification, dead-branch/dead-loop pruning, CFG unreachable block removal, and IR copy propagation / dead-temp elimination.
- **Backends & Debugger**: Visual Basic-Block CFG & IR, Intel-syntax x86-64 assembly emitter, Stack VM with `STDIN`, breakpoints (`F8`), step debugging (`F10` / `F11`), call stack/heap inspector, and profiler.
- **Win32 Studio UI**: Per-monitor DPI awareness, dark titlebar & scrollbars, Command Palette (`Ctrl+K`), Interactive Cheat Sheet (`F1`), multi-tab workspace (`Ctrl+N`/`O`/`S`/`W`), and persistent `%APPDATA%\Zaincompiler\settings.ini`.

---

## Repository Structure

- `final_compiler/Zaincompiler_Setup_v2.0.exe` — Official Windows installer package
- `src/` — Complete C++ compiler, CFG/x86-64 backend, Stack VM, and Win32 Studio IDE source code
- `examples/` — Sample `.mc` and ISO C++23 `.cpp` programs
- `tests/run_tests.ps1` — Automated compiler & regression test suite (28 test cases)
- `installer/` — Inno Setup script and installer branding assets

---

## License & Third-Party Notices

- Source code is licensed under the **[MIT License](LICENSE)**.
- See **[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)** for GCC Runtime Library Exception v3.1, MinGW runtime, external toolchain invocation, and Windows system library details.
