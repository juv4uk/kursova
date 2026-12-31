// Масиви фіксованого розміру: решето Ератосфена в глобальному масиві,
// сортування вставками локального масиву, множення матриць 3x3.
// Масив передається у функцію як вказівник на перший елемент.
extern "C" void print_i32(int v);
extern "C" int putchar(int c);

const int LIMIT = 50;
bool composite[LIMIT + 1];  // глобальний: нулі з коробки

void show(const int* a, int n) {
    for (int i = 0; i < n; ++i) {
        print_i32(a[i]);
        putchar(i + 1 < n ? ' ' : '\n');
    }
}

void insertion_sort(int a[], int n) {
    for (int i = 1; i < n; ++i) {
        int key = a[i];
        int j = i - 1;
        while (j >= 0 && a[j] > key) {
            a[j + 1] = a[j];
            --j;
        }
        a[j + 1] = key;
    }
}

void multiply(const int a[][3], const int b[][3], int out[][3]) {
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) {
            int s = 0;
            for (int k = 0; k < 3; ++k) s += a[i][k] * b[k][j];
            out[i][j] = s;
        }
}

int main() {
    // решето
    int primes[LIMIT];
    int count = 0;
    for (int i = 2; i <= LIMIT; ++i) {
        if (composite[i]) continue;
        primes[count++] = i;
        for (int j = i * i; j <= LIMIT; j += i) composite[j] = true;
    }
    show(primes, count);

    // сортування
    int data[] = {29, 3, 17, 8, 42, 1, 15, 23};
    const int n = sizeof(data) / sizeof(data[0]);
    insertion_sort(data, n);
    show(data, n);

    // матриці
    const int a[3][3] = {{1, 2, 3}, {4, 5, 6}, {7, 8, 9}};
    const int e[3][3] = {{1}, {0, 1}, {0, 0, 1}};  // одинична: решта — нулі
    int c[3][3];
    multiply(a, e, c);
    for (int i = 0; i < 3; ++i) show(c[i], 3);

    print_i32(sizeof(a));
    putchar('\n');
    return 0;
}
