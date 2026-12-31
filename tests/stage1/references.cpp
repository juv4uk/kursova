// Посилання в параметрах: T& і const T& — адреса аргументу й неявне розіменування.
int global_value = 7;

void bump(int& value) {
    value += 1;
}

void twice(int& value) {
    value = value * 2;
}

void chain(int& value) {
    bump(value);  // посилання передається далі своєю адресою
    twice(value);
}

void set_true(bool& flag) {
    flag = true;
}

void next_char(char& c) {
    ++c;
}

void inc_twice(int& value) {
    value++;
    ++value;
}

void set_unsigned(unsigned& value) {
    value = 0x7fu;
    value >>= 1;
}

void bump_global() {
    bump(global_value);
}

int read(int& value) {
    return value;
}

int sum_to(int& total, int n) {
    for (int i = 1; i <= n; ++i) total += i;
    return total;
}

int* address_of(int& value) {
    return &value;
}

// const T&: читати можна, писати — ні; const-змінну в T& не прив'язати.
int read_const(const int& value) {
    return value;
}

int read_const_twice(const int& value, int& copy) {
    copy = value;
    return value + copy;
}

int main() {
    int x = 1;
    bump(x);
    if (x != 2) return 1;
    twice(x);
    if (x != 4) return 2;
    chain(x);
    if (x != 10) return 3;
    if (read(x) != 10) return 4;
    inc_twice(x);
    if (x != 12) return 5;

    bool flag = false;
    set_true(flag);
    if (!flag) return 6;

    char c = 'A';
    next_char(c);
    if (c != 'B') return 7;

    unsigned mask = 0u;
    set_unsigned(mask);
    if (mask != 0x3fu) return 8;

    bump_global();
    if (global_value != 8) return 9;

    int total = 0;
    if (sum_to(total, 5) != 15 || total != 15) return 10;

    int* p = &x;
    if (*p != 12) return 11;
    if (address_of(x) != p) return 12;
    if (read_const(x) != 12) return 13;
    if (read_const(global_value) != 8) return 14;

    int copy = 0;
    if (read_const_twice(x, copy) != 24 || copy != 12) return 15;

    const int limit = 30;
    if (read_const(limit) != 30) return 16;
    return 0;
}
