$ErrorActionPreference = "Stop"

$exe = Join-Path $PSScriptRoot "..\minicpp.exe"
if (-not (Test-Path $exe)) {
    Write-Host "ERROR: minicpp.exe not found at $exe" -ForegroundColor Red
    exit 1
}

$tmpDir = Join-Path $PSScriptRoot "tmp_cases"
New-Item -ItemType Directory -Force -Path $tmpDir | Out-Null

$passed = 0
$failed = 0

function Assert-RunOutput {
    param(
        [string]$Name,
        [string]$FilePath,
        [string[]]$ExpectedLines,
        [string[]]$ExtraArgs = @()
    )
    $allArgs = @($FilePath) + $ExtraArgs
    $prevPref = $ErrorActionPreference
    $ErrorActionPreference = "Continue"
    $output = & $exe @allArgs 2>&1
    $exitCode = $LASTEXITCODE
    $ErrorActionPreference = $prevPref
    $actual = ($output | ForEach-Object { $_.ToString().TrimEnd() }) -join "`n"
    $expected = $ExpectedLines -join "`n"

    if ($exitCode -eq 0 -and $actual -eq $expected) {
        Write-Host "[PASS] $Name" -ForegroundColor Green
        $script:passed++
    } else {
        Write-Host "[FAIL] $Name (exit=$exitCode)" -ForegroundColor Red
        Write-Host "  Expected:`n$expected"
        Write-Host "  Actual:`n$actual"
        $script:failed++
    }
}

function Assert-ErrorCase {
    param(
        [string]$Name,
        [string]$Source,
        [int]$ExpectedExitCode,
        [string]$ExpectedSubstring
    )
    $path = Join-Path $tmpDir "$Name.mc"
    Set-Content -Path $path -Value $Source -Encoding UTF8
    $prevPref = $ErrorActionPreference
    $ErrorActionPreference = "Continue"
    $output = & $exe $path 2>&1
    $exitCode = $LASTEXITCODE
    $ErrorActionPreference = $prevPref
    $text = ($output | ForEach-Object { $_.ToString() }) -join "`n"

    if ($exitCode -eq $ExpectedExitCode -and $text -like "*$ExpectedSubstring*") {
        Write-Host "[PASS] $Name" -ForegroundColor Green
        $script:passed++
    } else {
        Write-Host "[FAIL] $Name (exit=$exitCode, expected=$ExpectedExitCode)" -ForegroundColor Red
        Write-Host "  Expected substring: $ExpectedSubstring"
        Write-Host "  Actual output: $text"
        $script:failed++
    }
}

# 1. Factorial
Assert-RunOutput -Name "factorial" `
    -FilePath (Join-Path $PSScriptRoot "..\examples\factorial.mc") `
    -ExpectedLines @("120", "720")

# 2. Fibonacci
Assert-RunOutput -Name "fibonacci" `
    -FilePath (Join-Path $PSScriptRoot "..\examples\fibonacci.mc") `
    -ExpectedLines @("0", "1", "1", "2", "3", "5", "8", "13", "21", "34")

# 3. Constant folding execution
Assert-RunOutput -Name "constant_folding_exec" `
    -FilePath (Join-Path $PSScriptRoot "..\examples\constant_folding.mc") `
    -ExpectedLines @("11", "14", "100")

# 4. Constant folding AST verification
$astOut = (& $exe (Join-Path $PSScriptRoot "..\examples\constant_folding.mc") --dump-ast --compile-only) -join "`n"
if ($astOut -like "*IntLiteral(11)*" -and $astOut -like "*IntLiteral(14)*" -and $astOut -like "*BoolLiteral(true)*") {
    Write-Host "[PASS] constant_folding_ast" -ForegroundColor Green
    $passed++
} else {
    Write-Host "[FAIL] constant_folding_ast" -ForegroundColor Red
    $failed++
}

# 5. Scoping, shadowing, unary, modulo, short-circuit
$scopingSrc = @"
int main() {
    int x = 10;
    if (true) {
        int x = 20;
        print(x);
    }
    print(x);
    print(-5 + 12 % 5);
    if (false && (1 / 0 == 0)) {
        print(999);
    } else {
        print(42);
    }
    if (true || (1 / 0 == 0)) {
        print(77);
    }
    return 0;
}
"@
$scopingPath = Join-Path $tmpDir "scoping.mc"
Set-Content -Path $scopingPath -Value $scopingSrc -Encoding UTF8
Assert-RunOutput -Name "scoping_and_short_circuit" `
    -FilePath $scopingPath `
    -ExpectedLines @("20", "10", "-3", "42", "77")

# 5b. Standard C++ style (#include, using namespace std, cout << ... << endl)
$cppStyleSrc = @"
#include <iostream>
using namespace std;
int main() {
    int a = 10;
    cout << a << endl;
    cout << a + 5;
    return 0;
}
"@
$cppStylePath = Join-Path $tmpDir "cpp_style.mc"
Set-Content -Path $cppStylePath -Value $cppStyleSrc -Encoding UTF8
Assert-RunOutput -Name "cpp_iostream_cout" `
    -FilePath $cppStylePath `
    -ExpectedLines @("10", "15")

# 5c. OOP (classes, constructors, inheritance, method overriding, private/public, this, for, break/continue, strings)
Assert-RunOutput -Name "oop_demo" `
    -FilePath (Join-Path $PSScriptRoot "..\examples\oop_demo.mc") `
    -ExpectedLines @("ID: 42", "Area: 15", "Scaled Area: 60", "Odd sum <= 7: 16")

# 6. Error cases
Assert-ErrorCase -Name "err_lexical" -Source "int main() { int x = 1 @ 2; return 0; }" -ExpectedExitCode 2 -ExpectedSubstring "Lexical Error on Line 1"
Assert-ErrorCase -Name "err_syntax_semicolon" -Source "int main() {`n  int x = 5`n  return 0;`n}" -ExpectedExitCode 3 -ExpectedSubstring "Syntax Error on Line 3"
Assert-ErrorCase -Name "err_undeclared_var" -Source "int main() {`n  x = 10;`n  return 0;`n}" -ExpectedExitCode 4 -ExpectedSubstring "Semantic Error on Line 2"
Assert-ErrorCase -Name "err_redeclared_var" -Source "int main() {`n  int x = 1;`n  int x = 2;`n  return 0;`n}" -ExpectedExitCode 4 -ExpectedSubstring "already declared in this scope"
Assert-ErrorCase -Name "err_arg_count" -Source "int add(int a, int b) { return a + b; }`nint main() { return add(1); }" -ExpectedExitCode 4 -ExpectedSubstring "expects 2 argument(s), but got 1"
Assert-ErrorCase -Name "err_no_main" -Source "int foo() { return 1; }" -ExpectedExitCode 4 -ExpectedSubstring "must define a 'main()' function"
Assert-ErrorCase -Name "err_div_zero" -Source "int main() {`n  int z = 0;`n  print(10 / z);`n  return 0;`n}" -ExpectedExitCode 5 -ExpectedSubstring "Division by zero"
Assert-ErrorCase -Name "err_private_access" -Source "class Box {`nprivate:`n  int secret;`n};`nint main() {`n  Box b;`n  b.secret = 5;`n  return 0;`n}" -ExpectedExitCode 4 -ExpectedSubstring "Cannot access private member"
Assert-ErrorCase -Name "err_break_outside_loop" -Source "int main() {`n  break;`n  return 0;`n}" -ExpectedExitCode 4 -ExpectedSubstring "not within a loop"

# 7. Zaincompiler Modern C++ Showcase (macros, double, string, arrays, default args, switch, ternary, class)
$modernSrc = @"
#include <iostream>
#define TAX_RATE 0.15
#define SCALE 2
using namespace std;

class Metric {
private:
    string label;
public:
    Metric(string lbl) {
        this->label = lbl;
    }
    string getLabel() {
        return label;
    }
};

double applyTax(double amount, double rate = TAX_RATE) {
    return amount + amount * rate;
}

int main() {
    Metric m("Batch Total");
    int items[] = {12, 7, 19, 4, 15};
    int sum = 0;

    for (int i = 0; i < items.size(); i++) {
        sum += items[i];
    }

    int bonus = (sum > 50) ? 10 : 0;
    double total = applyTax((sum + bonus) * SCALE);

    switch (items.size()) {
        case 5:
            cout << m.getLabel() << ": " << total << endl;
            break;
        default:
            cout << "Unexpected size" << endl;
            break;
    }
    return 0;
}
"@
$modernPath = Join-Path $tmpDir "modern_suite.mc"
Set-Content -Path $modernPath -Value $modernSrc -Encoding UTF8
Assert-RunOutput -Name "zain_modern_suite" `
    -FilePath $modernPath `
    -ExpectedLines @("Batch Total: 154.1")

# 8. Array parameter passing & bubbleSort
$sortSrc = @"
#include <iostream>
using namespace std;

void bubbleSort(int arr[], int n) {
    for (int i = 0; i < n - 1; i++) {
        for (int j = 0; j < n - i - 1; j++) {
            if (arr[j] > arr[j + 1]) {
                int tmp = arr[j];
                arr[j] = arr[j + 1];
                arr[j + 1] = tmp;
            }
        }
    }
}

int main() {
    int data[] = {42, 17, 9, 88, 23, 5};
    int n = data.size();
    bubbleSort(data, n);

    cout << "Sorted: ";
    for (int i = 0; i < n; i++) {
        cout << data[i];
        if (i < n - 1) cout << ", ";
    }
    cout << endl;
    return 0;
}
"@
$sortPath = Join-Path $tmpDir "sort.mc"
Set-Content -Path $sortPath -Value $sortSrc -Encoding UTF8
Assert-RunOutput -Name "zain_array_sort" `
    -FilePath $sortPath `
    -ExpectedLines @("Sorted: 5, 9, 17, 23, 42, 88")

# 9. cin >> + do-while + default parameters + double division
$cinSrc = @"
#include <iostream>
using namespace std;

int power(int base, int exp = 2) {
    int res = 1;
    int i = 0;
    if (exp == 0) return 1;
    do {
        res *= base;
        i++;
    } while (i < exp);
    return res;
}

int main() {
    int x;
    int y;
    cin >> x >> y;
    cout << "power(" << x << ") = " << power(x) << endl;
    cout << "power(" << x << ", 3) = " << power(x, 3) << endl;
    cout << "average = " << ((x + y) / 2.0) << endl;
    return 0;
}
"@
$cinPath = Join-Path $tmpDir "cin_do.mc"
Set-Content -Path $cinPath -Value $cinSrc -Encoding UTF8
Assert-RunOutput -Name "zain_cin_dowhile" `
    -FilePath $cinPath `
    -ExtraArgs @("--stdin", "4 12") `
    -ExpectedLines @("power(4) = 16", "power(4, 3) = 64", "average = 8")

# 10. Optimizer stats + Compiler Warnings (W0101, W0102) + CFG/ASM output
$optWarnSrc = @"
#include <iostream>
using namespace std;
int main() {
    int unusedVar = 99;
    int a = (3 + 4) * 2;
    int b = a + 0;
    bool flag = (10 > 5) && true;
    if (flag) {
        cout << "Folded: " << b << endl;
    } else {
        cout << "Dead" << endl;
    }
    return 0;
    cout << "Unreachable" << endl;
}
"@
$optWarnPath = Join-Path $tmpDir "opt_warn.mc"
Set-Content -Path $optWarnPath -Value $optWarnSrc -Encoding UTF8
$diagOut = (& $exe $optWarnPath --dump-warnings --dump-opt --dump-cfg --dump-asm) -join "`n"
if ($diagOut -like "*Folded: 14*" -and $diagOut -like "*W0101*" -and $diagOut -like "*W0102*" -and $diagOut -like "*global main*" -and $diagOut -like "*define int @main*") {
    Write-Host "[PASS] zain_opt_warnings_cfg_asm" -ForegroundColor Green
    $passed++
} else {
    Write-Host "[FAIL] zain_opt_warnings_cfg_asm" -ForegroundColor Red
    $failed++
}

# 11. Breakpoint + Execution Profiler
$profSrc = @"
int square(int x) { return x * x; }
int main() {
    int a = square(3);
    int b = square(4);
    print(a + b);
    return 0;
}
"@
$profPath = Join-Path $tmpDir "prof.mc"
Set-Content -Path $profPath -Value $profSrc -Encoding UTF8
$profOut = (& $exe $profPath --bp 5 --dump-profile) -join "`n"
if ($profOut -like "*Breakpoint paused at line 5*" -and $profOut -like "*25*" -and $profOut -like "*square*calls=2*") {
    Write-Host "[PASS] zain_breakpoint_profiler" -ForegroundColor Green
    $passed++
} else {
    Write-Host "[FAIL] zain_breakpoint_profiler" -ForegroundColor Red
    $failed++
}

# 12. Caret Diagnostics + Array Bounds Error (E0406)
Assert-ErrorCase -Name "zain_err_bounds" -Source "int main() {`n  int arr[2] = {1, 2};`n  print(arr[5]);`n  return 0;`n}" -ExpectedExitCode 5 -ExpectedSubstring "E0406"
Assert-ErrorCase -Name "zain_err_caret" -Source "int main() {`n  int x = 1 @ 2;`n  return 0;`n}" -ExpectedExitCode 2 -ExpectedSubstring "--> line 2:"

# 13. Full ISO C++20/23 STL Test Suite via minicpp.exe auto-native backend
$cpp23Out = (& $exe (Join-Path $PSScriptRoot "..\examples\modern_cpp23_suite.cpp") 2>&1) -join "`n"
if ($LASTEXITCODE -eq 0 -and
    $cpp23Out -like "*Range results: 4 16 36 64 100 144 196 256 324 400*" -and
    $cpp23Out -like "*Atomic counter: 40000*" -and
    $cpp23Out -like "*Async result: 3628800*" -and
    $cpp23Out -like "*ALL EXECUTED TESTS COMPLETED*") {
    Write-Host "[PASS] modern_cpp23_suite" -ForegroundColor Green
    $passed++
} else {
    Write-Host "[FAIL] modern_cpp23_suite" -ForegroundColor Red
    $failed++
}

# 14. Regression: std::cout without STL container headers & <cmath>
$stdCoutSrc = "#include <iostream>`nint main() { std::cout << `"ok:`" << 7 << `"\n`"; return 0; }"
$stdCoutPath = Join-Path $tmpDir "reg_std_cout.cpp"
Set-Content -Path $stdCoutPath -Value $stdCoutSrc -Encoding UTF8
Assert-RunOutput -Name "reg_std_cout" -FilePath $stdCoutPath -ExpectedLines @("ok:7")

$cmathSrc = "#include <iostream>`n#include <cmath>`nusing namespace std;`nint main() { cout << sqrt(25.0) << endl; return 0; }"
$cmathPath = Join-Path $tmpDir "reg_cmath.cpp"
Set-Content -Path $cmathPath -Value $cmathSrc -Encoding UTF8
Assert-RunOutput -Name "reg_cmath" -FilePath $cmathPath -ExpectedLines @("5")

# 15. Regression: comment mentioning <vector> must NOT route Mini-C++ arr.size() to native GCC
$commentMiniSrc = "#include <iostream>`n// note: mentions <vector> only in comment`nusing namespace std;`nint main() { int items[] = {1, 2, 3}; cout << items.size() << endl; return 0; }"
$commentMiniPath = Join-Path $tmpDir "reg_comment_mini.mc"
Set-Content -Path $commentMiniPath -Value $commentMiniSrc -Encoding UTF8
Assert-RunOutput -Name "reg_comment_no_false_native" -FilePath $commentMiniPath -ExpectedLines @("3")

# 16. Regression: empty stdin gives clean EOF to native C++ instead of blocking
$eofSrc = "#include <iostream>`nint main() { int x = 0; if (std::cin >> x) std::cout << x; else std::cout << `"eof`"; return 0; }"
$eofPath = Join-Path $tmpDir "reg_native_eof.cpp"
Set-Content -Path $eofPath -Value $eofSrc -Encoding UTF8
Assert-RunOutput -Name "reg_native_eof" -FilePath $eofPath -ExpectedLines @("eof")

Remove-Item -Recurse -Force $tmpDir

Write-Host ""
Write-Host "Test Summary: $passed passed, $failed failed." -ForegroundColor Cyan
if ($failed -gt 0) {
    exit 1
}
