// Масиви фіксованого розміру: локальні й глобальні, ініціалізація {...} з нулями
// для пропущених, розмір з const int і з {...}, sizeof, розпад у вказівник,
// параметри T a[] і T a[][N], двовимірні масиви, масив вказівників, const-масив.
extern "C" void print_i32(int v);
extern "C" int putchar(int c);
void print_int(int v) { print_i32(v); putchar(10); }
const int N = 5;
int g[N] = {1, 2, 3};
bool flags[4] = {true, false, true};
int m[2][3] = {{1, 2, 3}, {4, 5, 6}};
int flat[2][2] = {7, 8, 9};

int sum(const int* a, int n) {
    int s = 0;
    for (int i = 0; i < n; ++i) s += a[i];
    return s;
}
int sum2(int a[], int n) { return sum(a, n); }
int rowsum(int r[][3], int i) { return r[i][0] + r[i][1] + r[i][2]; }

int main() {
    int a[] = {5, 4, 3, 2, 1};
    print_int(sizeof(a));
    print_int(sizeof a / sizeof a[0]);
    print_int(sizeof(a) / sizeof(a[0]));
    print_int(sum(a, 5));
    print_int(sum2(g, N));
    int b[10] = {};
    for (int i = 0; i < 10; ++i) b[i] = i * i;
    print_int(sum(b, 10));
    int c[N * 2];
    c[0] = 42; print_int(c[0]);
    print_int(flags[0] + flags[1] + flags[2] + flags[3]);
    print_int(rowsum(m, 1));
    print_int(m[0][2] * 10 + flat[1][0]);
    print_int(flat[1][1]);
    int* p = a + 2;
    print_int(*p + p[1] + p[-1]);
    print_int(&a[4] - a);
    int* ptrs[3] = {&a[0], &b[3], nullptr};
    print_int(*ptrs[0] + *ptrs[1] + (ptrs[2] == nullptr));
    int local2[2][2] = {{1}, {2, 3}};
    print_int(local2[0][0] * 1000 + local2[0][1] * 100 + local2[1][0] * 10 + local2[1][1]);
    const int ca[3] = {9, 8, 7};
    print_int(ca[1]);
    print_int(sizeof(int[4]));
    print_int(sizeof(m) + sizeof(m[0]));
    print_int(sizeof((a)));
    int& r = a[1];
    r = 100;
    print_int(a[1]);
    a[2] += 10; a[3]++; ++a[4];
    print_int(a[2] + a[3] + a[4]);
    return 0;
}
