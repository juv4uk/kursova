// Динамічний масив, що росте вдвічі: new[], копіювання, delete[] старого.
// Місткість і розмір передаються за посиланням, масив — за посиланням на вказівник.
extern "C" int putchar(int c);
extern "C" void print_i32(int v);

void push(int*& data, int& size, int& capacity, int value) {
    if (size == capacity) {
        int new_capacity = capacity == 0 ? 1 : capacity * 2;
        int* fresh = new int[new_capacity];
        for (int i = 0; i < size; ++i) fresh[i] = data[i];
        delete[] data;  // delete[] nullptr теж можна
        data = fresh;
        capacity = new_capacity;
        print_i32(capacity);
        putchar(' ');
    }
    data[size++] = value;
}

int main() {
    int* data = nullptr;
    int size = 0, capacity = 0;
    for (int i = 1; i <= 50; ++i) push(data, size, capacity, i * 3);
    putchar('\n');
    int sum = 0;
    for (const int* p = data; p < data + size; ++p) sum += *p;
    print_i32(sum);
    putchar('\n');
    delete[] data;
    return size;
}
