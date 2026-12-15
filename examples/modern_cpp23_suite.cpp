#include <iostream>
#include <iomanip>
#include <string>
#include <vector>
#include <array>
#include <tuple>
#include <map>
#include <unordered_map>
#include <set>
#include <memory>
#include <optional>
#include <variant>
#include <any>
#include <functional>
#include <algorithm>
#include <numeric>
#include <ranges>
#include <concepts>
#include <compare>
#include <span>
#include <bit>
#include <charconv>
#include <string_view>
#include <type_traits>
#include <utility>
#include <thread>
#include <mutex>
#include <atomic>
#include <future>
#include <chrono>
#include <filesystem>
#include <source_location>
#include <format>
#include <numbers>
#include <limits>
#include <cstdint>

using namespace std;

// --------------------------------------------------
// 1. Compile-time features
// --------------------------------------------------

constexpr int factorial(int n) {
    return n <= 1 ? 1 : n * factorial(n - 1);
}

consteval int compile_time_square(int n) {
    return n * n;
}

static_assert(factorial(5) == 120);
static_assert(compile_time_square(8) == 64);

// --------------------------------------------------
// 2. Templates and concepts
// --------------------------------------------------

template<typename T>
concept Numeric = is_arithmetic_v<T>;

template<Numeric T>
T add(T a, T b) {
    return a + b;
}

template<typename T>
requires requires(T a, T b) {
    a + b;
}
auto generic_add(T a, T b) {
    return a + b;
}

// --------------------------------------------------
// 3. Variadic templates and fold expressions
// --------------------------------------------------

template<typename... Args>
auto sum(Args... args) {
    return (args + ...);
}

// --------------------------------------------------
// 4. Perfect forwarding
// --------------------------------------------------

template<typename T>
void forwarding_test(T&& value) {
    cout << "Forwarding type: "
         << (is_lvalue_reference_v<T> ? "L-value" : "R-value")
         << '\n';
}

// --------------------------------------------------
// 5. Move semantics
// --------------------------------------------------

struct MoveTest {
    vector<int> data;

    MoveTest() : data(1000, 42) {}

    MoveTest(MoveTest&& other) noexcept
        : data(move(other.data)) {}

    MoveTest(const MoveTest&) = default;
};

// --------------------------------------------------
// 6. Lambda expressions
// --------------------------------------------------

void lambda_test() {
    int x = 10;

    auto lambda = [x](int y) mutable {
        return x + y;
    };

    cout << "Lambda result: " << lambda(20) << '\n';

    auto generic_lambda = [](auto a, auto b) {
        return a + b;
    };

    cout << "Generic lambda: "
         << generic_lambda(10, 20.5) << '\n';
}

// --------------------------------------------------
// 7. STL containers and algorithms
// --------------------------------------------------

void stl_test() {
    vector<int> values{5, 2, 8, 1, 9, 3};

    ranges::sort(values);

    cout << "Sorted vector: ";

    for (auto value : values)
        cout << value << ' ';

    cout << '\n';

    auto result = accumulate(
        values.begin(), values.end(), 0
    );

    cout << "Vector sum: " << result << '\n';

    array<int, 5> arr{1, 2, 3, 4, 5};

    cout << "Array size: " << arr.size() << '\n';
}

// --------------------------------------------------
// 8. Ranges and views
// --------------------------------------------------

void ranges_test() {
    auto result =
        views::iota(1, 21)
        | views::filter([](int n) {
              return n % 2 == 0;
          })
        | views::transform([](int n) {
              return n * n;
          });

    cout << "Range results: ";

    for (auto n : result)
        cout << n << ' ';

    cout << '\n';
}

// --------------------------------------------------
// 9. Optional, variant and any
// --------------------------------------------------

void modern_types_test() {
    optional<int> number = 42;

    variant<int, double, string> value = "Modern C++";

    any anything = 123;

    cout << "Optional: " << number.value() << '\n';

    cout << "Variant: " << get<string>(value) << '\n';

    cout << "Any: " << any_cast<int>(anything) << '\n';
}

// --------------------------------------------------
// 10. Smart pointers
// --------------------------------------------------

void smart_pointer_test() {
    auto ptr = make_unique<int>(100);

    auto shared = make_shared<string>("C++ Modern");

    cout << "Unique pointer: " << *ptr << '\n';
    cout << "Shared pointer: " << *shared << '\n';
}

// --------------------------------------------------
// 11. Structured bindings
// --------------------------------------------------

void structured_binding_test() {
    pair<int, string> data{1, "Compiler"};

    auto [id, name] = data;

    cout << "Structured binding: "
         << id << " " << name << '\n';
}

// --------------------------------------------------
// 12. Three-way comparison (C++20)
// --------------------------------------------------

void comparison_test() {
    int a = 10;
    int b = 20;

    auto result = a <=> b;

    cout << "Three-way comparison: ";

    if (result < 0)
        cout << "Less\n";
    else if (result > 0)
        cout << "Greater\n";
    else
        cout << "Equal\n";
}

// --------------------------------------------------
// 13. Bit manipulation (C++20)
// --------------------------------------------------

void bit_test() {
    unsigned int value = 16;

    cout << "Bit width: " << bit_width(value) << '\n';
    cout << "Popcount: " << popcount(value) << '\n';
    cout << "Has single bit: "
         << has_single_bit(value) << '\n';
}

// --------------------------------------------------
// 14. Span (C++20)
// --------------------------------------------------

void span_test() {
    array<int, 4> data{10, 20, 30, 40};

    span<int> view(data);

    cout << "Span size: " << view.size() << '\n';

    for (int n : view)
        cout << n << ' ';

    cout << '\n';
}

// --------------------------------------------------
// 15. String view
// --------------------------------------------------

void string_view_test() {
    string_view text = "Modern Compiler";

    cout << "String view: " << text << '\n';
    cout << "Length: " << text.size() << '\n';
}

// --------------------------------------------------
// 16. Multithreading
// --------------------------------------------------

void threading_test() {
    atomic<int> counter{0};

    vector<thread> workers;

    for (int i = 0; i < 4; ++i) {
        workers.emplace_back([&counter]() {
            for (int j = 0; j < 10000; ++j)
                counter.fetch_add(1);
        });
    }

    for (auto& worker : workers)
        worker.join();

    cout << "Atomic counter: " << counter << '\n';
}

// --------------------------------------------------
// 17. Futures and asynchronous execution
// --------------------------------------------------

void async_test() {
    auto future = async(launch::async, [] {
        return factorial(10);
    });

    cout << "Async result: " << future.get() << '\n';
}

// --------------------------------------------------
// 18. Filesystem
// --------------------------------------------------

void filesystem_test() {
    auto path = filesystem::current_path();

    cout << "Current directory: "
         << path.string() << '\n';
}

// --------------------------------------------------
// 19. Source location (C++20)
// --------------------------------------------------

void source_location_test(
    source_location loc = source_location::current()
) {
    cout << "Source file: " << loc.file_name() << '\n';
    cout << "Source line: " << loc.line() << '\n';
}

// --------------------------------------------------
// 20. C++23: std::expected feature detection
// --------------------------------------------------

#ifdef __cpp_lib_expected
#include <expected>
#endif

// --------------------------------------------------
// 21. Compiler information
// --------------------------------------------------

void compiler_information() {
    cout << "\nCompiler information\n";
    cout << "--------------------\n";

#ifdef __clang__
    cout << "Compiler: Clang\n";
#elif defined(__GNUC__)
    cout << "Compiler: GCC\n";
#elif defined(_MSC_VER)
    cout << "Compiler: Microsoft Visual C++\n";
#else
    cout << "Compiler: Unknown\n";
#endif

#ifdef __cplusplus
    cout << "C++ standard value: " << __cplusplus << '\n';
#endif

#ifdef __cpp_concepts
    cout << "Concepts: Supported\n";
#endif

#ifdef __cpp_impl_coroutine
    cout << "Coroutines: Supported\n";
#endif

#ifdef __cpp_lib_ranges
    cout << "Ranges: Supported\n";
#endif

#ifdef __cpp_lib_format
    cout << "std::format: Supported\n";
#endif

#ifdef __cpp_lib_expected
    cout << "std::expected: Supported\n";
#endif

#ifdef __cpp_lib_print
    cout << "std::print: Supported\n";
#endif
}

// --------------------------------------------------
// MAIN
// --------------------------------------------------

int main() {
    cout << "====================================\n";
    cout << " MODERN C++ COMPILER TEST SUITE\n";
    cout << "====================================\n\n";

    cout << "1. Templates: "
         << add(10, 20) << '\n';

    cout << "2. Generic addition: "
         << generic_add(10.5, 20.5) << '\n';

    cout << "3. Fold expression: "
         << sum(1, 2, 3, 4, 5) << '\n';

    forwarding_test(10);

    int x = 10;
    forwarding_test(x);

    cout << "4. Factorial: "
         << factorial(6) << '\n';

    MoveTest object;
    MoveTest moved = move(object);

    cout << "5. Move semantics: "
         << moved.data.size() << '\n';

    lambda_test();
    stl_test();
    ranges_test();
    modern_types_test();
    smart_pointer_test();
    structured_binding_test();
    comparison_test();
    bit_test();
    span_test();
    string_view_test();
    threading_test();
    async_test();
    filesystem_test();
    source_location_test();

    compiler_information();

    cout << "\n====================================\n";
    cout << " ALL EXECUTED TESTS COMPLETED\n";
    cout << "====================================\n";

    return 0;
}
