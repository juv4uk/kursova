// Читання й запис через char* і bool* — байтові: сусідні елементи буфера
// не псуються, а char-глобальна читається зі знаковим розширенням.
extern "C" void print_i32(int value);

char glyph = 65;

int main() {
    char* p = new char[4];
    p[0] = 65;
    p[1] = 66;
    p[2] = 67;
    p[3] = 68;
    print_i32(p[0]);
    print_i32(p[1]);
    print_i32(p[2]);
    print_i32(p[3]);
    if (p[0] != 'A' || p[3] != 'D') return 1;
    p[1] = p[1] + 1;
    if (p[1] != 'C') return 2;
    delete[] p;

    bool* b = new bool[3];
    b[0] = true;
    b[1] = false;
    b[2] = true;
    if (!b[0] || b[1] || !b[2]) return 3;
    delete[] b;

    char* g = &glyph;
    *g = 255;
    if (glyph != -1) return 4;
    if (*g != -1) return 5;
    return 0;
}
