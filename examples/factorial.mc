// Factorial example (recursive + iterative)
int factorial_rec(int n) {
    if (n <= 1) {
        return 1;
    }
    return n * factorial_rec(n - 1);
}

int factorial_iter(int n) {
    int result = 1;
    int i = 2;
    while (i <= n) {
        result = result * i;
        i = i + 1;
    }
    return result;
}

int main() {
    print(factorial_rec(5));   // 120
    print(factorial_iter(6));  // 720
    return 0;
}
