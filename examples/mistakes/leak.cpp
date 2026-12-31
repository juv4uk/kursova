// Типова помилка: витік. Пам'ять виділено, а delete забули.
// Сторінка після main покаже, скільки блоків лишилося на купі.
extern "C" void print_i32(int v);

int* make(int v) { return new int(v); }

int main() {
    int sum = 0;
    for (int i = 0; i < 5; ++i) {
        int* p = make(i);
        sum += *p;
        if (i % 2 == 0) delete p;  // непарні так і лишаться на купі
    }
    print_i32(sum);
    return 0;
}
