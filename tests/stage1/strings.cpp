// Рядкові літерали: const char* у даних модуля, однакові літерали — одна копія.
extern "C" void print_i32(int value);

void print_str(const char* s) {
    while (*s) {
        print_i32(*s);
        ++s;
    }
}

int text_len(const char* s) {
    int n = 0;
    while (s[n]) ++n;
    return n;
}

bool same(const char* a, const char* b) {
    while (*a && *a == *b) {
        ++a;
        ++b;
    }
    return *a == *b;
}

int main() {
    print_str("hi");
    if (text_len("hello") != 5) return 1;
    if (!same("self", "self")) return 2;
    if (same("self", "other")) return 3;
    if (text_len("") != 0) return 4;

    if (text_len("a\nb") != 3) return 5;
    if (text_len("tab\tx") != 5) return 6;
    if (text_len("q\"q") != 3) return 7;
    if (text_len("back\\") != 5) return 8;
    if (text_len("ab" "cd") != 4) return 9;
    if (text_len("a\0b") != 1) return 10;

    const char* first = "self";
    const char* second = "self";
    if (first != second) return 11;

    const char* text = "kcc";
    if (text[0] != 'k') return 12;
    if (text[2] != 'c') return 13;
    return 0;
}
