# Third-Party Notices & Distribution Hygiene

## 1. Original Application Code & Icon
All compiler passes (`src/lexer.*`, `src/parser.*`, `src/ast.*`, `src/semantic.*`, `src/optimizer.*`, `src/cfg_ir.*`, `src/x86_codegen.*`, `src/codegen.*`, `src/vm.*`, `src/native_cpp.*`, `src/ide_bridge.*`), the Win32 IDE (`src/ide_win32.cpp`), and the embedded application icon (`src/app.ico`) are standalone original assets without copied third-party code, external emblem artwork, or bundled trademark assets.

## 2. Static Toolchain Runtime (`libstdc++`, `libgcc`, MinGW Runtime)
When built with MinGW/GCC (`-static`), the compiled executables link against:
- **GCC Runtime Libraries (`libgcc`, `libstdc++`)**: Licensed under the **GNU General Public License v3.0 with the GCC Runtime Library Exception (version 3.1)**. Under the GCC Runtime Library Exception, compiling and distributing executables built with GCC does **not** require releasing your own application source code under the GPL, provided all compilation units follow eligible compilation processes (standard `g++` compilation).
- **MinGW Runtime & Win32 Import Libraries (`mingwrt` / `w32api`)**: Permissive / public-domain-style Windows API import definitions and C runtime startup glue.

## 3. External System C++20/23 Compiler (`src/native_cpp.cpp`)
`minicpp.exe` and `minicpp_ide.exe` do **not** bundle or redistribute `g++.exe`, `clang++.exe`, or WinLibs/GCC binaries. For programs using full ISO C++20/23 standard library headers, `native_cpp.cpp` detects and invokes an external `g++` or `clang++` already installed by the user on their own machine.
- If you later choose to bundle a third-party compiler toolchain (such as GCC/WinLibs) inside an installer alongside `minicpp_ide.exe`, you must include that distribution's license text and comply with GPLv3 source-availability requirements for the bundled compiler binaries themselves.

## 4. Windows System Libraries & Fonts
- The IDE dynamically links standard Windows OS components (`kernel32`, `user32`, `gdi32`, `gdiplus`, `comctl32`, `comdlg32`, `dwmapi.dll`, `uxtheme.dll`, `Msftedit.dll`).
- UI and editor typography (`Segoe UI`, `Cascadia Code`, `JetBrains Mono`, `Consolas`) only use fonts already installed on the host operating system via `EnumFontFamiliesExA` / `CreateFontA`. No font files are bundled or redistributed.
