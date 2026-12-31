// Перший шматок самозбірки: лексер мовою kcc. Читає програму з вводу
// (getchar), ділить на токени і друкує їх по одному в рядку: рядок джерела,
// вид і текст. Вид токена — enum, розбір першого символу — switch.
extern "C" int getchar();
extern "C" int putchar(int c);
extern "C" void print_i32(int v);

enum Kind { END, IDENT, KEYWORD, NUMBER, STRING, CHAR, PUNCT };

const char* kind_names[] = {"кінець", "ім'я", "слово", "число", "рядок", "символ", "знак"};
const char* keywords[] = {"int",   "bool",   "char",  "void",    "const",  "struct", "if",
                          "else",  "while",  "for",   "return",  "break",  "continue",
                          "true",  "false",  "new",   "delete",  "sizeof", "nullptr", "extern"};
const int KEYWORD_COUNT = sizeof(keywords) / sizeof(keywords[0]);

const int MAX_TEXT = 64;

struct Token {
    Kind kind;
    int line;
    int len;
    char text[MAX_TEXT];
};

struct Lexer {
    int ch;     // поточний символ, -1 — кінець вводу
    int ahead;  // наступний: щоб відрізнити // від /
    int line;
};

void next_char(Lexer& lx) {
    if (lx.ch == '\n') lx.line++;
    lx.ch = lx.ahead;
    if (lx.ahead != -1) lx.ahead = getchar();
}

bool is_letter(int c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }
bool is_digit(int c) { return c >= '0' && c <= '9'; }
bool is_space(int c) {
    switch (c) {
        case ' ':
        case '\t':
        case '\n':
        case '\r': return true;
        default: return false;
    }
}

bool same(const char* a, const char* b) {
    while (*a && *a == *b) {
        ++a;
        ++b;
    }
    return *a == *b;
}

void take(Lexer& lx, Token& t) {
    if (t.len < MAX_TEXT - 1) t.text[t.len++] = lx.ch;
    next_char(lx);
}

void skip_space_and_comments(Lexer& lx) {
    for (;;) {
        while (is_space(lx.ch)) next_char(lx);
        if (lx.ch != '/' || lx.ahead != '/') return;
        while (lx.ch != '\n' && lx.ch != -1) next_char(lx);
    }
}

// Двосимвольні знаки: == != <= >= += -= *= && || ++ -- ->
bool pair(int a, int b) {
    switch (a) {
        case '=':
        case '!':
        case '<':
        case '>':
        case '*': return b == '=';
        case '+': return b == '=' || b == '+';
        case '-': return b == '=' || b == '-' || b == '>';
        case '&':
        case '|': return b == a;
        default: return false;
    }
}

void next_token(Lexer& lx, Token& t) {
    skip_space_and_comments(lx);
    t.len = 0;
    t.line = lx.line;
    if (lx.ch == -1) {
        t.kind = END;
    } else if (is_letter(lx.ch)) {
        while (is_letter(lx.ch) || is_digit(lx.ch)) take(lx, t);
        t.text[t.len] = '\0';
        t.kind = IDENT;
        for (int i = 0; i < KEYWORD_COUNT; ++i)
            if (same(t.text, keywords[i])) t.kind = KEYWORD;
    } else if (is_digit(lx.ch)) {
        while (is_digit(lx.ch)) take(lx, t);
        t.kind = NUMBER;
    } else if (lx.ch == '"' || lx.ch == '\'') {
        int quote = lx.ch;
        t.kind = quote == '"' ? STRING : CHAR;  // ?: з двох значень Kind лишається Kind
        take(lx, t);
        while (lx.ch != quote && lx.ch != -1 && lx.ch != '\n') {
            if (lx.ch == '\\') take(lx, t);
            take(lx, t);
        }
        if (lx.ch == quote) take(lx, t);
    } else {
        t.kind = PUNCT;
        int first = lx.ch;
        take(lx, t);
        if (pair(first, lx.ch)) take(lx, t);
    }
    t.text[t.len] = '\0';
}

void print_str(const char* s) {
    while (*s) putchar(*s++);
}

int main() {
    Lexer lx = {' ', getchar(), 1};
    Token t;
    int count = 0;
    for (;;) {
        next_token(lx, t);
        if (t.kind == END) break;
        ++count;
        print_i32(t.line);
        putchar('\t');
        print_str(kind_names[t.kind]);
        putchar('\t');
        print_str(t.text);
        putchar('\n');
    }
    print_str("токенів: ");
    print_i32(count);
    putchar('\n');
    return 0;
}
