// break, continue, вкладені цикли, for без частин, коротке обчислення && ||,
// присвоєння як вираз, префіксні й постфіксні ++/--, прототип до визначення.
extern "C" void print_i32(int v);
extern "C" int putchar(int c);

bool loud(bool v, int tag);

int sum_odd(int n) {
    int s = 0;
    for (int i = 0; i < n; i++) {
        if (i % 2 == 0) continue;
        if (i > 15) break;
        s += i;
    }
    return s;
}

int pairs(int n) {
    int count = 0;
    int i = 0;
    while (true) {
        if (++i > n) break;
        for (int j = i; j <= n; ++j) {
            if ((i + j) % 3 == 0) continue;
            count++;
        }
    }
    return count;
}

int countdown(int n) {
    int steps = 0;
    for (;;) {
        if (n-- <= 0) break;
        steps = steps + 1;
    }
    return steps * 10 + n;
}

int main() {
    print_i32(sum_odd(100));
    print_i32(pairs(6));
    print_i32(countdown(4));
    int a, b = 7, c = -b;
    a = b = 3;
    print_i32(a * 100 + b * 10 - c);
    if (loud(false, 1) && loud(true, 2)) putchar('X');
    if (loud(true, 3) || loud(true, 4)) putchar('Y');
    putchar('\n');
    bool t = !(a == 5) || b != 3;
    print_i32(t);
    int r = 17;
    r %= 5;
    r *= 6;
    r /= 4;
    r -= 1;
    return r;
}

bool loud(bool v, int tag) {
    putchar('0' + tag);
    return v;
}
