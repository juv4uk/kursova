// Прототипи і взаємна рекурсія, void-функції, функції без параметрів.
extern "C" void print_i32(int v);
extern "C" int putchar(int c);

bool is_even(int n);
bool is_odd(int n) { return n == 0 ? false : is_even(n - 1); }
bool is_even(int n) { if (n == 0) return true; return is_odd(n - 1); }

int fib(int n) { return n < 2 ? n : fib(n - 1) + fib(n - 2); }

void line(void) { putchar('\n'); }

int gcd(int a, int b) {
    while (b != 0) {
        int t = a % b;
        a = b;
        b = t;
    }
    return a;
}

int main() {
    for (int i = 0; i < 15; ++i) {
        print_i32(fib(i));
        putchar(is_even(i) ? 'e' : 'o');
        putchar(' ');
    }
    line();
    print_i32(gcd(1071, 462));
    line();
    return gcd(84, 36);
}
