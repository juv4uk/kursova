// FizzBuzz до 30: умови, залишок, логічні оператори.
extern "C" int putchar(int c);
extern "C" void print_i32(int v);

void word(int a, int b, int c, int d) { putchar(a); putchar(b); putchar(c); putchar(d); }

int main() {
    int i = 1;
    while (i <= 30) {
        bool fizz = i % 3 == 0, buzz = i % 5 == 0;
        if (fizz) word('F', 'i', 'z', 'z');
        if (buzz) word('B', 'u', 'z', 'z');
        if (!fizz && !buzz) print_i32(i);
        putchar('\n');
        i = i + 1;
    }
    return 0;
}
