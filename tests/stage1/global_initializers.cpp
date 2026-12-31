// Глобальні ініціалізатори: масиви зі списком, рядкові масиви, масиви
// вказівників, глобальний const char* зі сталим літералом; сталі вирази в
// enum, безіменне enum, вказівник на const-структуру.
enum Color { RED, GREEN = 5, BLUE, LAST = BLUE + 10 };
enum { LIMIT = 4, WIDTH = LIMIT * 2 };

const int N = 3;
int g[N] = {1, 2, 3};
int empty[4];
char hex_digits[] = "0123456789abcdef";
const char* greeting = "hello";
const char* names[] = {"red", "green", "blue"};

struct Instr {
    int op;
    int arg;
};

const Instr* first(const Instr* code, int n) {
    int i = 0;
    while (i < n) {
        if (code[i].op == 1) return &code[i];
        ++i;
    }
    return nullptr;
}

int main() {
    if (g[0] != 1) return 1;
    if (g[2] != 3) return 2;
    if (empty[3] != 0) return 3;
    if (hex_digits[0] != '0') return 4;
    if (hex_digits[15] != 'f') return 5;
    if (hex_digits[16] != 0) return 6;
    if (greeting[0] != 'h') return 7;
    if (greeting[4] != 'o') return 8;
    if (names[1][0] != 'g') return 9;
    if (names[2][2] != 'u') return 10;
    if (names[2][3] != 'e') return 20;
    if (names[0][3] != 0) return 11;
    if (LAST != 16) return 13;
    if (WIDTH != 8) return 14;
    if (BLUE != 6) return 15;
    if (GREEN != 5) return 16;
    Instr code[2];
    code[0].op = 0;
    code[1].op = 1;
    code[1].arg = 7;
    const Instr* f = first(code, 2);
    if (f == nullptr) return 17;
    if (f->arg != 7) return 18;
    if (f != &code[1]) return 19;
    return 0;
}
