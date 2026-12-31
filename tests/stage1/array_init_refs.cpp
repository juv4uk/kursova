// Ініціалізатор локального масиву { ... } і посилання на поле чи елемент.
extern "C" void print_i32(int value);

struct Buf {
    int len;
    int cap;
};

void bump(Buf& b) {
    b.len = b.len + 1;
    b.cap = b.cap + 2;
}

void add_one(int& value) {
    value = value + 1;
}

int main() {
    int numbers[4] = { 1, 2, 3 };
    if (numbers[0] != 1) return 1;
    if (numbers[2] != 3) return 2;
    if (numbers[3] != 0) return 3;

    char letters[3] = { 'a', 'b' };
    if (letters[0] != 'a') return 4;
    if (letters[1] != 'b') return 5;
    if (letters[2] != 0) return 6;

    Buf bufs[2];
    bufs[0].len = 5;
    bufs[0].cap = 7;
    bump(bufs[0]);
    if (bufs[0].len != 6) return 7;
    if (bufs[0].cap != 9) return 8;

    int values[2];
    values[1] = 10;
    add_one(values[1]);
    if (values[1] != 11) return 9;

    Buf single;
    single.len = 0;
    single.cap = 1;
    bump(single);
    if (single.len != 1) return 10;
    if (single.cap != 3) return 11;

    print_i32(numbers[2]);
    return 0;
}
