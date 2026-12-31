// Рекурсивний факторіал 1!..12! (13! уже не влазить в int).
extern "C" int putchar(int c);
extern "C" void print_i32(int v);

int factorial(int n) {
    if (n <= 1) return 1;
    return n * factorial(n - 1);
}

int main() {
    for (int i = 1; i <= 12; ++i) {
        print_i32(i);
        putchar('!');
        putchar(' ');
        putchar('=');
        putchar(' ');
        print_i32(factorial(i));
        putchar('\n');
    }
    return factorial(5);  // 120 — код виходу
}
