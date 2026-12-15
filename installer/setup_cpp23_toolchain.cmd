@echo off
title Zaincompiler - Optional C++20/23 Toolchain Setup
echo ============================================================
echo   Zaincompiler - C++20/23 External Compiler Check ^& Setup
echo ============================================================
echo.
echo Built-in Mini-C++ code works offline with zero extra tools.
echo Full C++20/23 STL (^<vector^>, ^<ranges^>, ^<thread^>, std::cout)
echo uses an installed GCC 11+ or Clang 14+ compiler.
echo.

where g++ >nul 2>nul
if %errorlevel%==0 (
    echo [OK] Found g++ on PATH:
    g++ --version | findstr /n "^" | findstr "^1:"
    echo.
    echo You are all set!
    pause
    exit /b 0
)

if exist "C:\Users\Public\WinLibs64\bin\g++.exe" (
    echo [OK] Found WinLibs GCC at C:\Users\Public\WinLibs64\bin\g++.exe
    echo You are all set!
    pause
    exit /b 0
)

where winget >nul 2>nul
if %errorlevel% neq 0 (
    echo [INFO] winget was not found on this PC.
    echo To enable full C++20/23 STL support, install WinLibs GCC or LLVM Clang
    echo and re-run Zaincompiler.
    pause
    exit /b 1
)

echo No C++20/23 compiler detected. Installing WinLibs GCC via winget...
echo.
winget install --id BrechtSanders.WinLibs.POSIX.UCRT --exact --accept-source-agreements --accept-package-agreements
echo.
echo Setup finished. Re-open Zaincompiler to run full C++20/23 code!
pause
