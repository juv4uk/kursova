// Типова помилка: розіменування nullptr.
extern "C" void print_i32(int v);

int* find(int* a, int n, int value) {
    for (int i = 0; i < n; ++i)
        if (a[i] == value) return a + i;
    return nullptr;
}

int main() {
    int* a = new int[3]();
    int* hit = find(a, 3, 7);  // сімки немає — отримаємо nullptr
    print_i32(*hit);           // а тут його розіменовуємо
    delete[] a;
    return 0;
}
