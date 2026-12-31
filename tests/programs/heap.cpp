// new/delete: динамічний масив, що росте вдвічі, двовимірний масив int**,
// new T(), повторне використання звільнених блоків.
extern "C" void print_i32(int v);
extern "C" int putchar(int c);

void show(int v) { print_i32(v); putchar(' '); }

int* grow(int* old, int size, int new_capacity) {
    int* fresh = new int[new_capacity];
    for (int i = 0; i < size; ++i) fresh[i] = old[i];
    delete[] old;
    return fresh;
}

int** make_table(int rows, int cols) {
    int** t = new int*[rows];
    for (int r = 0; r < rows; ++r) {
        t[r] = new int[cols];
        for (int c = 0; c < cols; ++c) t[r][c] = (r + 1) * (c + 1);
    }
    return t;
}

void free_table(int** t, int rows) {
    for (int r = 0; r < rows; ++r) delete[] t[r];
    delete[] t;
}

int main() {
    int capacity = 2, size = 0;
    int* data = new int[capacity];
    for (int i = 1; i <= 100; ++i) {
        if (size == capacity) {
            capacity *= 2;
            data = grow(data, size, capacity);
        }
        data[size++] = i * i;
    }
    show(capacity); show(size); show(data[99]); show(data[0] + data[1]);
    putchar('\n');
    delete[] data;

    int** t = make_table(5, 7);
    int trace = 0;
    for (int i = 0; i < 5; ++i) trace += t[i][i];
    show(trace); show(t[4][6]);
    putchar('\n');
    free_table(t, 5);

    int* zero = new int();
    int* seven = new int(7);
    show(*zero); show(*seven);
    delete zero;
    delete seven;

    // Багато циклів виділення/звільнення: купа не росте без меж.
    int total = 0;
    for (int round = 0; round < 1000; ++round) {
        int* tmp = new int[16];
        tmp[15] = round;
        total += tmp[15];
        delete[] tmp;
    }
    show(total);
    putchar('\n');

    int* nothing = nullptr;
    delete nothing;  // delete nullptr — нічого не робить
    return 0;
}
