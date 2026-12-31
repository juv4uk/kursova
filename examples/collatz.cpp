// Гіпотеза Коллатца: найдовша послідовність для стартів до 1000.
extern "C" int putchar(int c);
extern "C" void print_i32(int v);

int steps(int n) {
    int k = 0;
    while (n != 1) {
        if (n % 2 == 0) n /= 2;
        else n = 3 * n + 1;
        k++;
    }
    return k;
}

int main() {
    int best = 1, best_steps = 0;
    for (int n = 1; n < 1000; ++n) {
        int s = steps(n);
        if (s > best_steps) {
            best = n;
            best_steps = s;
        }
    }
    print_i32(best);
    putchar(' ');
    print_i32(best_steps);
    putchar('\n');
    return 0;
}
