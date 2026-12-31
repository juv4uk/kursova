// Прості числа до 100 перебором дільників.
extern "C" int putchar(int c);
extern "C" void print_i32(int v);

bool is_prime(int n) {
    if (n < 2) return false;
    for (int d = 2; d * d <= n; ++d)
        if (n % d == 0) return false;
    return true;
}

int main() {
    int count = 0;
    for (int n = 2; n < 100; n++) {
        if (!is_prime(n)) continue;
        if (count > 0) putchar(' ');
        print_i32(n);
        count += 1;
    }
    putchar('\n');
    return count;  // 25
}
