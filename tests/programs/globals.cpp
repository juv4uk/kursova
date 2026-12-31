// Глобальні змінні: лічильники, const, глобальний вказівник.
extern "C" void print_i32(int v);
extern "C" int putchar(int c);

const int kLimit = 10;
int calls = 0;
int last = -1;
bool ready = true;
int* where = nullptr;

int step(int v) {
    calls++;
    last = v;
    return v + 1;
}

int main() {
    int v = 0;
    while (v < kLimit) v = step(v);
    where = &last;
    *where += 100;
    print_i32(calls); putchar(' ');
    print_i32(last); putchar(' ');
    print_i32(ready); putchar(' ');
    print_i32(where == &last);
    putchar('\n');
    return calls;
}
