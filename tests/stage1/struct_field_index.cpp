// Поле-вказівник структури з індексацією, ++ на полі й запис у b.data[i].
extern "C" void print_i32(int value);

struct Buf {
    char* data;
    int len;
    int cap;
};

int main() {
    Buf b;
    b.cap = 4;
    b.len = 0;
    b.data = new char[b.cap];
    b.data[b.len++] = 'a';
    b.data[b.len++] = 'b';
    b.data[b.len++] = 'c';
    print_i32(b.len);
    print_i32(b.data[0]);
    print_i32(b.data[2]);
    if (b.len != 3) return 1;
    if (b.data[1] != 'b') return 2;
    int i = 0;
    b.data[i] = b.data[i] + 1;
    if (b.data[0] != 'b') return 3;
    delete[] b.data;
    return 0;
}
