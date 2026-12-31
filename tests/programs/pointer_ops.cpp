// Вказівники: &, *, арифметика, різниця, порівняння, вказівник на вказівник,
// const-коректність, nullptr.
extern "C" void print_i32(int v);
extern "C" int putchar(int c);

void show(int v) { print_i32(v); putchar(' '); }

void swap(int* a, int* b) {
    int t = *a;
    *a = *b;
    *b = t;
}

int sum(const int* begin, const int* end) {
    int s = 0;
    for (const int* p = begin; p != end; ++p) s += *p;
    return s;
}

void sort(int* a, int n) {
    for (int i = 0; i < n; ++i)
        for (int* p = a; p < a + n - 1 - i; p++)
            if (*p > *(p + 1)) swap(p, p + 1);
}

int* max_of(int* a, int* b) { return *a >= *b ? a : b; }

void set_through(int** pp, int value) { **pp = value; }

int main() {
    int x = 3, y = 8;
    int* px = &x;
    int* py = &y;
    swap(px, py);
    show(x); show(y);
    *px += 100;
    show(x);
    *max_of(&x, &y) = 0;  // повертаємо вказівник і пишемо через нього
    show(x); show(y);
    putchar('\n');

    int* a = new int[8];
    int seed = 17;
    for (int i = 0; i < 8; ++i) {
        seed = (seed * 31 + 7) % 101;
        a[i] = seed;
    }
    sort(a, 8);
    for (int* p = a; p != a + 8; ++p) show(*p);
    putchar('\n');
    show(sum(a, a + 8));
    show(sum(a + 2, a + 5));
    int* last = &a[7];
    show(last - a);
    show(*(last - 1) <= *last);
    show(a < last);
    putchar('\n');

    int** pp = &px;
    set_through(pp, 55);
    show(x);
    pp = &py;
    **pp = 66;
    show(y);
    int* nothing = nullptr;
    show(nothing == nullptr);
    show(!nothing);
    show(px ? 1 : 2);
    const int* ro = &x;
    show(*ro + 1);
    int* const fixed = &y;
    *fixed = 7;
    show(y);
    show(sizeof(int) + sizeof(bool));  // sizeof(int*) у wasm32 — 4, а рідний x86-64 дасть 8
    putchar('\n');

    bool* flags = new bool[4]();
    flags[2] = true;
    int count = 0;
    for (int i = 0; i < 4; ++i) count += flags[i];
    show(count);
    putchar('\n');
    delete[] flags;
    delete[] a;
    return x % 50;
}
