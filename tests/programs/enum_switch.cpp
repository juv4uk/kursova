// enum і switch: значення за замовчуванням і явні, enum у структурі й масиві,
// switch з провалюванням, default посередині, break усередині циклу,
// continue крізь switch, static_cast<int> і static_cast<enum>.
extern "C" void print_i32(int v);
extern "C" int putchar(int c);

void out(int v) {
    print_i32(v);
    putchar('\n');
}
void say(const char* s) {
    while (*s) putchar(*s++);
    putchar('\n');
}

enum Color { RED, GREEN = 5, BLUE, LAST = BLUE + 10 };
enum { LIMIT = 4, WIDTH = LIMIT * 2 };
enum Op { ADD, SUB, MUL, DIV, NEG };

struct Instr {
    Op op;
    int arg;
};

Color favourite = GREEN;
const char* color_names[] = {"red", "", "", "", "", "green", "blue"};

const char* name_of(Color c) {
    switch (c) {
        case RED: return "червоний";
        case GREEN: return "зелений";
        case BLUE: return "синій";
        default: return "інший";
    }
}

int eval(const Instr* code, int n) {
    int acc = 0;
    for (int i = 0; i < n; ++i) {
        switch (code[i].op) {
            case ADD: acc += code[i].arg; break;
            case SUB: acc -= code[i].arg; break;
            case MUL: acc *= code[i].arg; break;
            case DIV:
                if (code[i].arg == 0) continue;  // continue — до циклу, крізь switch
                acc /= code[i].arg;
                break;
            case NEG: acc = -acc;
        }
    }
    return acc;
}

int classify(char c) {
    switch (c) {
        case 'a': case 'e': case 'i': case 'o': case 'u': return 1;
        case ' ': return 0;
        default:
            if (c >= '0' && c <= '9') return 3;
            return 2;
    }
}

int fallthrough(int x) {
    int r = 0;
    switch (x) {
        case 1: r += 1;
        case 2: r += 10;
        default: r += 100;
        case 3: r += 1000; break;
        case 4: { int local = 7; r = local; }
    }
    return r;
}

int main() {
    out(RED + GREEN + BLUE + LAST);
    out(LIMIT + WIDTH);
    say(name_of(favourite));
    say(name_of(static_cast<Color>(6)));
    say(name_of(static_cast<Color>(1)));
    say(color_names[BLUE]);
    Color c = BLUE;
    c = c == BLUE ? RED : GREEN;
    out(c);
    out(static_cast<int>(LAST) * 2);
    Instr prog[] = {{ADD, 7}, {MUL, 6}, {DIV, 0}, {SUB, 2}, {DIV, 4}, {NEG, 0}};
    out(eval(prog, sizeof(prog) / sizeof(prog[0])));
    const char* text = "kcc 2 o";
    int counts[4] = {};
    for (const char* p = text; *p; ++p) counts[classify(*p)]++;
    for (int i = 0; i < 4; ++i) out(counts[i]);
    for (int x = 0; x <= 5; ++x) out(fallthrough(x));
    int hits = 0;
    for (int i = 0; i < 10; ++i) {
        switch (i % 3) {
            case 0: break;
            case 1: hits += 1; break;
            case 2: hits += 10;
        }
        if (i == 8) break;
    }
    out(hits);
    switch (5) {}
    out(sizeof(Color) + sizeof(Instr));
    return 0;
}
