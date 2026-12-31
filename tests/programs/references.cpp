// Посилання: параметри за посиланням, псевдоніми, const T& до тимчасових,
// посилання на вказівник і на елемент масиву.
extern "C" void print_i32(int v);
extern "C" int putchar(int c);

int counter = 0;

void show(const int& v) { print_i32(v); putchar(' '); }

void swap(int& a, int& b) {
    int t = a;
    a = b;
    b = t;
}

void bump(int& c) { c++; counter++; }

int twice(const int& v) { return v * 2; }

void advance_ptr(int*& p, int n) { p += n; }

void fill(int* a, int n, const int& value) {
    for (int i = 0; i < n; ++i) a[i] = value + i;
}

int main() {
    int a = 1, b = 2;
    swap(a, b);
    show(a); show(b);

    int& alias = a;
    alias = 40;
    show(a);
    int* pa = &alias;  // адреса посилання — адреса самого a
    *pa += 2;
    show(alias);

    bump(a);
    bump(alias);
    bump(counter);
    show(a); show(counter);

    show(twice(21));        // тимчасове значення
    show(twice(a + b));     // вираз — теж тимчасове
    const int& temp = a * 10;
    show(temp);
    putchar('\n');

    int* arr = new int[6];
    fill(arr, 6, 10);
    int& third = arr[2];
    third = -1;
    int* p = arr;
    advance_ptr(p, 3);
    show(*p);
    show(arr[2]);
    show(p - arr);
    int sum = 0;
    for (int i = 0; i < 6; ++i) sum += arr[i];
    show(sum);
    putchar('\n');
    delete[] arr;
    return counter;
}
