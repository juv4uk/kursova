// break/continue у вкладених циклах, for без частин, короткі && і ||.
extern "C" void print_i32(int v);
extern "C" int putchar(int c);

int touch(int counter) { return counter + 1; }

bool side(bool value) {
    putchar(value ? 'T' : 'F');
    return value;
}

int main() {
    int total = 0;
    for (int i = 0; i < 10; ++i) {
        if (i == 7) break;
        if (i % 2 == 1) continue;
        for (int j = 0;; j++) {
            if (j > i) break;
            total += j;
        }
    }
    print_i32(total);
    putchar('\n');

    // короткі обчислення: друга частина не виконується
    if (side(false) && side(true)) putchar('!');
    if (side(true) || side(false)) putchar('+');
    putchar('\n');

    int k = 0;
    while (true) {
        k++;
        if (k < 5) continue;
        break;
    }
    int n = 0;
    for (;;) {
        n = touch(n);
        if (n == 3) break;
    }
    return total + k + n;
}
