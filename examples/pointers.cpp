// Тема 29 на одній сторінці: вказівник, посилання, new і delete.
extern "C" int putchar(int c);
extern "C" void print_i32(int v);

void say(int a, int b, int c) { putchar(a); putchar(b); putchar(c); }
void show(int v) { print_i32(v); putchar(' '); }

// Обмін через вказівники: викликач передає адреси.
void swap_ptr(int* a, int* b) {
    int t = *a;
    *a = *b;
    *b = t;
}

// Обмін через посилання: те саме, але без & у виклику і без * всередині.
void swap_ref(int& a, int& b) {
    int t = a;
    a = b;
    b = t;
}

// Масив на купі: new[] повертає вказівник на перший елемент.
int* squares(int n) {
    int* a = new int[n];
    for (int* p = a; p != a + n; ++p) *p = (p - a) * (p - a);
    return a;
}

int main() {
    int x = 1, y = 2;
    swap_ptr(&x, &y);
    say('p', 't', 'r'); putchar(':'); putchar(' '); show(x); show(y); putchar('\n');
    swap_ref(x, y);
    say('r', 'e', 'f'); putchar(':'); putchar(' '); show(x); show(y); putchar('\n');

    int* a = squares(10);
    int sum = 0;
    for (int i = 0; i < 10; ++i) {
        show(a[i]);
        sum += *(a + i);  // a[i] і *(a + i) — одне й те саме
    }
    putchar('\n');
    delete[] a;  // new[] — delete[]; забудеш — сторінка покаже витік

    int* one = new int(sum);
    int& alias = *one;
    alias += 1;
    show(*one);
    putchar('\n');
    delete one;
    return 0;
}
