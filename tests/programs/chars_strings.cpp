// char і рядки: літерали, масиви char, const char*, перетворення int -> char
// з обрізанням до 8 біт зі знаком, getchar до кінця вводу.
extern "C" int putchar(int c);
extern "C" int getchar();
extern "C" void print_i32(int v);

void puts_(const char* s) {
    while (*s) putchar(*s++);
}
void line(const char* s) {
    puts_(s);
    putchar('\n');
}
void num(int v) {
    print_i32(v);
    putchar('\n');
}
int length(const char* s) {
    int n = 0;
    while (s[n] != '\0') ++n;
    return n;
}
bool same(const char* a, const char* b) {
    while (*a && *a == *b) {
        ++a;
        ++b;
    }
    return *a == *b;
}
char upper(char c) { return c >= 'a' && c <= 'z' ? c - 'a' + 'A' : c; }

const char* greeting = "Привіт, kcc";
const char* names[] = {"int", "bool", "char", "struct"};
char buffer[32] = "global";
const char hex[] = "0123456789abcdef";

struct Word {
    const char* text;
    int len;
};

int main() {
    line("hello" ", " "world");
    line(greeting);
    num(sizeof("abc"));
    num(sizeof(char) + sizeof(hex));
    num(length(names[3]));
    num(same("abc", "abc") * 10 + same("abc", "abd"));
    char word[] = "kcc";
    word[0] = upper(word[0]);
    line(word);
    num(sizeof(word));
    char local[8] = {'h', 'i'};
    line(local);
    buffer[6] = '!';
    line(buffer);
    char c = 300;  // обрізання: 300 - 256 = 44
    num(c);
    char d = 127;
    ++d;  // 127 + 1 у char дає -128
    num(d);
    d += 200;
    num(d);
    int sum = 0;
    for (const char* p = hex; *p; ++p) sum += *p;
    num(sum);
    Word w = {"слово", length("слово")};  // UTF-8: 10 байт
    num(w.len);
    putchar(hex[255 / 16]);
    putchar(hex[255 % 16]);
    putchar('\n');
    num('A' + 1);
    num('\t' + '\\' + '\'' + '"');
    // ввід: рахуємо рядки, слова й літери
    int lines = 0, words = 0, letters = 0;
    bool in_word = false;
    int ch = getchar();
    while (ch != -1) {
        if (ch == '\n') ++lines;
        bool space = ch == ' ' || ch == '\n' || ch == '\t';
        if (!space && !in_word) ++words;
        in_word = !space;
        if (upper(ch) >= 'A' && upper(ch) <= 'Z') ++letters;
        putchar(upper(ch));
        ch = getchar();
    }
    num(lines * 10000 + words * 100 + letters);
    return 0;
}
