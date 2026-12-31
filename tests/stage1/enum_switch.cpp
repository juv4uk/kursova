// enum як сталі i32 та switch із групами case/default і break.
enum Kind { END, IDENT, NUMBER = 10, CHARACTER };
enum Op { OP_ADD = 0x6a, OP_SUB = 0x6b, OP_MUL = 0x6c };

int classify(int value) {
    switch (value) {
        case 'a':
        case 'A': return IDENT;
        case OP_ADD: return NUMBER;
        default: return END;
    }
}

int main() {
    int result = 0;
    switch (2) {
        case 1: result = 1; break;
        case 2: result = 2; break;
        default: result = 3;
    }
    if (classify('a') != IDENT) return 1;
    if (classify('A') != IDENT) return 2;
    if (classify(OP_ADD) != NUMBER) return 3;
    if (classify(77) != END) return 4;
    if (result != 2) return 5;
    return OP_SUB - OP_ADD + 1;
}
