// Constant folding & operator precedence test
int main() {
    int x = 3 + 4 * 2;          // folded to 11
    int y = (3 + 4) * 2;        // folded to 14
    bool ok = (10 > 5) && true; // folded to true (1)
    print(x);
    print(y);
    if (ok) {
        print(100);
    } else {
        print(0);
    }
    return 0;
}
