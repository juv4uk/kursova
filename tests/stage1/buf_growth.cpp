// Фактичний шлях Buf зі self/kcc.cpp: ріст, копіювання, звільнення й повтор.
struct Buf {
    char* data;
    int len;
    int cap;
};

void buf_init(Buf& b) {
    b.cap = 4;
    b.len = 0;
    b.data = new char[b.cap];
}

void buf_free(Buf& b) {
    delete[] b.data;
    b.data = nullptr;
    b.len = 0;
    b.cap = 0;
}

void buf_byte(Buf& b, int x) {
    if (b.len == b.cap) {
        char* bigger = new char[b.cap * 2];
        for (int i = 0; i < b.len; ++i) bigger[i] = b.data[i];
        delete[] b.data;
        b.data = bigger;
        b.cap = b.cap * 2;
    }
    b.data[b.len++] = static_cast<char>(x & 0xff);
}

int main() {
    Buf b;
    buf_init(b);
    for (int i = 0; i < 40; ++i) buf_byte(b, i);
    if (b.len != 40) return 1;
    if (b.cap < 40) return 2;
    if (b.data[0] != 0) return 3;
    if (b.data[39] != 39) return 4;
    buf_free(b);
    if (b.data != nullptr) return 5;
    for (int round = 0; round < 5; ++round) {
        buf_init(b);
        for (int i = 0; i < 100; ++i) buf_byte(b, i * 3);
        if (b.data[99] != static_cast<char>((99 * 3) & 0xff)) return 6;
        buf_free(b);
    }
    return 0;
}
