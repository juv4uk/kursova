// kcc мовою kcc — stage 1. Його збирає stage 0 (kcc на C++, src/), і він
// так само компілює підмножину C++ у WebAssembly. Читає програму з вводу
// (getchar) і віддає байти .wasm на вивід (putchar). Помилка — текст на
// вивід і код виходу 1.
//
// За Віртом: один прохід. Парсер одразу пише код wasm, дерева розбору немає.
// Зараз мова stage 1 — int, bool, char, типізовані вказівники й void;
// локальні кадри та глобальні скаляри в лінійній пам'яті; адреса локального
// чи глобального скаляра через &, читання й запис через *. Динамічна купа
// та арифметика вказівників ще не підтримані.
// Ця сама програма — правильний C++, тож g++ теж її збирає: так перевіряємо,
// що stage 1 у wasm і в рідній збірці дає ті самі байти.
extern "C" int getchar();
extern "C" int putchar(int c);
extern "C" void exit(int code);

// ------------------------------------------------------------ дрібниці

void print_str(const char* s) {
    while (*s) putchar(*s++);
}

void print_int(int v) {
    if (v < 0) {
        putchar('-');
        v = -v;
    }
    if (v >= 10) print_int(v / 10);
    putchar('0' + v % 10);
}

bool same(const char* a, const char* b) {
    while (*a && *a == *b) {
        ++a;
        ++b;
    }
    return *a == *b;
}

void copy_str(char* dst, const char* src, int cap) {
    int i = 0;
    while (src[i] && i < cap - 1) {
        dst[i] = src[i];
        ++i;
    }
    dst[i] = '\0';
}

int str_len(const char* s) {
    int n = 0;
    while (s[n]) ++n;
    return n;
}

// ------------------------------------------------------------ буфер байтів

struct Buf {
    char* data;
    int len;
    int cap;
};

// Обмежений пул звільнених блоків буферів компілятора. Stage 1 поки не
// повертає delete[] у bump-купу, тому Buf сам повторно використовує char-блоки.
const int MAX_CHAR_BUFFER_BLOCKS = 1024;
struct CharBufferBlock {
    char* data;
    int capacity;
};
CharBufferBlock char_buffer_blocks[MAX_CHAR_BUFFER_BLOCKS];
int char_buffer_block_count = 0;
int char_buffer_capacity = 0;

char* take_char_buffer(int required) {
    for (int i = 0; i < char_buffer_block_count; ++i) {
        if (char_buffer_blocks[i].data != nullptr &&
            char_buffer_blocks[i].capacity >= required) {
            char* data = char_buffer_blocks[i].data;
            char_buffer_capacity = char_buffer_blocks[i].capacity;
            char_buffer_blocks[i].data = nullptr;
            char_buffer_blocks[i].capacity = 0;
            return data;
        }
    }
    char_buffer_capacity = required;
    return new char[required];
}

void return_char_buffer(char* data, int capacity) {
    if (data == nullptr) return;
    for (int i = 0; i < char_buffer_block_count; ++i) {
        if (char_buffer_blocks[i].data == nullptr) {
            char_buffer_blocks[i].data = data;
            char_buffer_blocks[i].capacity = capacity;
            return;
        }
    }
    if (char_buffer_block_count < MAX_CHAR_BUFFER_BLOCKS) {
        char_buffer_blocks[char_buffer_block_count].data = data;
        char_buffer_blocks[char_buffer_block_count].capacity = capacity;
        ++char_buffer_block_count;
        return;
    }
    int smallest = 0;
    for (int i = 1; i < char_buffer_block_count; ++i) {
        if (char_buffer_blocks[i].capacity < char_buffer_blocks[smallest].capacity)
            smallest = i;
    }
    if (capacity > char_buffer_blocks[smallest].capacity) {
        char_buffer_blocks[smallest].data = data;
        char_buffer_blocks[smallest].capacity = capacity;
    }
}

void buf_init(Buf& b) {
    b.cap = 256;
    b.len = 0;
    b.data = take_char_buffer(b.cap);
    b.cap = char_buffer_capacity;
}

void buf_free(Buf& b) {
    return_char_buffer(b.data, b.cap);
    b.data = nullptr;
    b.len = 0;
    b.cap = 0;
}

void buf_byte(Buf& b, int x) {
    if (b.len == b.cap) {
        int bigger_capacity = b.cap * 2;
        char* bigger = take_char_buffer(bigger_capacity);
        bigger_capacity = char_buffer_capacity;
        for (int i = 0; i < b.len; ++i) bigger[i] = b.data[i];
        return_char_buffer(b.data, b.cap);
        b.data = bigger;
        b.cap = bigger_capacity;
    }
    b.data[b.len++] = static_cast<char>(x & 0xff);
}

void buf_bytes(Buf& b, const Buf& src) {
    for (int i = 0; i < src.len; ++i) buf_byte(b, src.data[i]);
}

// LEB128 без знака і зі знаком — так wasm пише всі числа.
void buf_uleb(Buf& b, unsigned v) {
    for (;;) {
        unsigned byte = v & 0x7fu;
        v >>= 7;
        if (v != 0) byte |= 0x80u;
        buf_byte(b, static_cast<int>(byte));
        if (v == 0) return;
    }
}

void buf_sleb(Buf& b, int v) {
    for (;;) {
        int byte = v & 0x7f;
        v >>= 7;
        bool done = (v == 0 && (byte & 0x40) == 0) || (v == -1 && (byte & 0x40) != 0);
        if (!done) byte |= 0x80;
        buf_byte(b, byte);
        if (done) return;
    }
}

void buf_name(Buf& b, const char* s) {
    int n = str_len(s);
    buf_uleb(b, static_cast<unsigned>(n));
    for (int i = 0; i < n; ++i) buf_byte(b, s[i]);
}

// Секція wasm: id, розмір, вміст.
void buf_section(Buf& out, int id, const Buf& content) {
    buf_byte(out, id);
    buf_uleb(out, static_cast<unsigned>(content.len));
    buf_bytes(out, content);
}

// ------------------------------------------------------------ лексер

enum Kind { END, IDENT, NUMBER, CHAR, STRING, PUNCT };

const int MAX_TEXT = 64;
const int MAX_STRING_LITERAL = 128;  // байти літералу після розкриття escape-послідовностей

struct Token {
    Kind kind;
    int line;
    int value;
    bool unsigned_literal;
    char text[MAX_TEXT];
    char sval[MAX_STRING_LITERAL];  // вміст рядкового літералу без лапок
    int slen;
};

struct Lexer {
    int ch;
    int ahead;
    int line;
};

Lexer lx;
Token cur;
Token nxt;
Token after_nxt;

void error(const char* msg) {
    print_str("self: рядок ");
    print_int(cur.line);
    print_str(": ");
    print_str(msg);
    if (cur.kind != END) {
        print_str(" (біля '");
        print_str(cur.text);
        print_str("')");
    }
    putchar('\n');
    exit(1);
}

void next_char() {
    if (lx.ch == '\n') lx.line++;
    lx.ch = lx.ahead;
    if (lx.ahead != -1) lx.ahead = getchar();
}

bool is_letter(int c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }
bool is_digit(int c) { return c >= '0' && c <= '9'; }
bool is_hex_digit(int c) {
    return is_digit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}
int hex_value(int c) {
    if (is_digit(c)) return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return c - 'A' + 10;
}

void skip_space() {
    for (;;) {
        while (lx.ch == ' ' || lx.ch == '\t' || lx.ch == '\n' || lx.ch == '\r') next_char();
        if (lx.ch == '/' && lx.ahead == '/') {
            while (lx.ch != '\n' && lx.ch != -1) next_char();
        } else if (lx.ch == '/' && lx.ahead == '*') {
            next_char();
            next_char();
            while (!(lx.ch == '*' && lx.ahead == '/')) {
                if (lx.ch == -1) error("незакритий коментар");
                next_char();
            }
            next_char();
            next_char();
        } else {
            return;
        }
    }
}

void take(Token& t) {
    if (t.value < MAX_TEXT - 1) t.text[t.value++] = static_cast<char>(lx.ch);
    next_char();
}

int escape() {
    next_char();  // '\'
    int c = lx.ch;
    next_char();
    switch (c) {
        case 'n': return '\n';
        case 't': return '\t';
        case 'r': return '\r';
        case '0': return 0;
        case '\\': return '\\';
        case '\'': return '\'';
        case '"': return '"';
        default: error("невідома послідовність \\"); return 0;
    }
}

// Двосимвольні знаки.
bool pair(int a, int b) {
    switch (a) {
        case '=':
        case '!':
        case '*':
        case '/':
        case '%': return b == '=';
        case '<':
        case '>': return b == '=' || b == a;
        case '+': return b == '=' || b == '+';
        case '-': return b == '=' || b == '-' || b == '>';
        case '&':
        case '|': return b == a || b == '=';
        case '^': return b == '=';
        default: return false;
    }
}

void lex(Token& t) {
    skip_space();
    t.line = lx.line;
    t.value = 0;
    t.unsigned_literal = false;
    t.text[0] = '\0';
    if (lx.ch == -1) {
        t.kind = END;
        return;
    }
    if (is_letter(lx.ch)) {
        while (is_letter(lx.ch) || is_digit(lx.ch)) take(t);
        t.text[t.value] = '\0';
        t.kind = IDENT;
        return;
    }
    if (is_digit(lx.ch)) {
        int v = 0;
        bool hex = lx.ch == '0' && (lx.ahead == 'x' || lx.ahead == 'X');
        if (hex) {
            take(t);
            take(t);
            if (!is_hex_digit(lx.ch)) error("після 0x очікувалась шістнадцяткова цифра");
            while (is_hex_digit(lx.ch)) {
                if (v > 0x07ffffff) error("шістнадцятковий літерал не влазить у int");
                v = v * 16 + hex_value(lx.ch);
                take(t);
            }
        } else {
            while (is_digit(lx.ch)) {
                v = v * 10 + (lx.ch - '0');
                take(t);
            }
        }
        if (lx.ch == 'u' || lx.ch == 'U') {
            t.unsigned_literal = true;
            take(t);
        }
        t.text[t.value] = '\0';
        t.kind = NUMBER;
        t.value = v;
        return;
    }
    if (lx.ch == '\'') {
        next_char();
        int c = lx.ch;
        if (c == '\\') c = escape();
        else next_char();
        if (lx.ch != '\'') error("незакритий символьний літерал");
        next_char();
        t.kind = CHAR;
        t.value = c;
        t.text[0] = '\'';
        t.text[1] = '\0';
        return;
    }
    if (lx.ch == '"') {
        next_char();
        int n = 0;
        while (lx.ch != '"') {
            if (lx.ch == -1 || lx.ch == '\n') error("незакритий рядок");
            int c = lx.ch;
            if (c == '\\') c = escape();
            else next_char();
            if (n == MAX_STRING_LITERAL - 1) error("рядковий літерал задовгий");
            t.sval[n++] = static_cast<char>(c);
        }
        next_char();
        t.sval[n] = '\0';
        t.slen = n;
        t.kind = STRING;
        return;
    }
    t.kind = PUNCT;
    int first = lx.ch;
    take(t);
    if (pair(first, lx.ch)) {
        take(t);
        if ((first == '<' || first == '>') && lx.ch == '=') take(t);
    }
    t.text[t.value] = '\0';
}

void advance() {
    cur = nxt;
    nxt = after_nxt;
    lex(after_nxt);
}

bool is(const char* s) { return (cur.kind == PUNCT || cur.kind == IDENT) && same(cur.text, s); }

bool accept(const char* s) {
    if (!is(s)) return false;
    advance();
    return true;
}

void expect(const char* s) {
    if (!accept(s)) {
        print_str("self: рядок ");
        print_int(cur.line);
        print_str(": очікувалось '");
        print_str(s);
        print_str("', а маємо '");
        print_str(cur.kind == END ? "кінець" : cur.text);
        print_str("'\n");
        exit(1);
    }
}

void expect_ident(char* out) {
    if (cur.kind != IDENT) error("очікувалось ім'я");
    copy_str(out, cur.text, MAX_TEXT);
    advance();
}

// ------------------------------------------------------------ типи й символи

enum Ty {
    TY_VOID, TY_INT, TY_UINT, TY_BOOL, TY_CHAR,
    TY_INT_PTR, TY_UINT_PTR, TY_BOOL_PTR, TY_CHAR_PTR,
    TY_CONST_INT_PTR, TY_CONST_UINT_PTR, TY_CONST_BOOL_PTR, TY_CONST_CHAR_PTR,
    TY_INT_REF, TY_UINT_REF, TY_BOOL_REF, TY_CHAR_REF,
    TY_CONST_INT_REF, TY_CONST_UINT_REF, TY_CONST_BOOL_REF, TY_CONST_CHAR_REF,
    TY_NULLPTR,
    // Номери структур, посилань на них і масивів лежать поза перелічувачами
    // (100..600+), тож межа тримає весь діапазон у межах enum: інакше читання
    // такого Ty — невизначена поведінка в C++ (ловить UBSan).
    TY_LIMIT = 1023
};

// Структура - це Ty з індексом у таблиці structs; вказівник на структуру -
// окремий діапазон. Так тип лишається одним значенням Ty, як і решта.
const int TY_STRUCT_BASE = 100;
const int TY_STRUCT_PTR_BASE = 200;
const int TY_STRUCT_REF_BASE = 300;        // T& для структури
const int TY_CONST_STRUCT_REF_BASE = 400;  // const T& для структури
const int TY_ARRAY_BASE = 500;             // масиви (елемент і кількість)
const int TY_CONST_STRUCT_PTR_BASE = 600;  // const S* для структури

bool is_struct(Ty t) { return t >= TY_STRUCT_BASE && t < TY_STRUCT_PTR_BASE; }
bool is_const_struct_ptr(Ty t) {
    return t >= TY_CONST_STRUCT_PTR_BASE && t < TY_CONST_STRUCT_PTR_BASE + 100;
}
bool is_struct_ptr(Ty t) {
    return (t >= TY_STRUCT_PTR_BASE && t < TY_STRUCT_REF_BASE) || is_const_struct_ptr(t);
}
bool is_struct_ref(Ty t) { return t >= TY_STRUCT_REF_BASE && t < TY_CONST_STRUCT_REF_BASE; }
bool is_const_struct_ref(Ty t) { return t >= TY_CONST_STRUCT_REF_BASE && t < TY_ARRAY_BASE; }

Ty struct_ptr_ty(int i);
int struct_index(Ty t);
// Посилання T& зберігається як адреса об'єкта й розіменовується неявно.
bool is_reference(Ty t) {
    return t == TY_INT_REF || t == TY_UINT_REF || t == TY_BOOL_REF || t == TY_CHAR_REF ||
           t == TY_CONST_INT_REF || t == TY_CONST_UINT_REF ||
           t == TY_CONST_BOOL_REF || t == TY_CONST_CHAR_REF ||
           is_struct_ref(t) || is_const_struct_ref(t);
}

bool is_const_reference(Ty t) {
    return t == TY_CONST_INT_REF || t == TY_CONST_UINT_REF ||
           t == TY_CONST_BOOL_REF || t == TY_CONST_CHAR_REF || is_const_struct_ref(t);
}

Ty ref_target(Ty t) {
    if (t == TY_INT_REF || t == TY_CONST_INT_REF) return TY_INT;
    if (t == TY_UINT_REF || t == TY_CONST_UINT_REF) return TY_UINT;
    if (t == TY_BOOL_REF || t == TY_CONST_BOOL_REF) return TY_BOOL;
    if (t == TY_CHAR_REF || t == TY_CONST_CHAR_REF) return TY_CHAR;
    if (is_struct_ref(t)) return static_cast<Ty>(TY_STRUCT_BASE + (t - TY_STRUCT_REF_BASE));
    if (is_const_struct_ref(t)) return static_cast<Ty>(TY_STRUCT_BASE + (t - TY_CONST_STRUCT_REF_BASE));
    return TY_VOID;
}

Ty ref_of(Ty base, bool referent_const) {
    if (base == TY_INT) return referent_const ? TY_CONST_INT_REF : TY_INT_REF;
    if (base == TY_UINT) return referent_const ? TY_CONST_UINT_REF : TY_UINT_REF;
    if (base == TY_BOOL) return referent_const ? TY_CONST_BOOL_REF : TY_BOOL_REF;
    if (base == TY_CHAR) return referent_const ? TY_CONST_CHAR_REF : TY_CHAR_REF;
    if (is_struct(base)) {
        if (referent_const) return static_cast<Ty>(TY_CONST_STRUCT_REF_BASE + (base - TY_STRUCT_BASE));
        return static_cast<Ty>(TY_STRUCT_REF_BASE + (base - TY_STRUCT_BASE));
    }
    if (base == TY_VOID) error("посилання на void не підтримується");
    error("такий тип у посиланні поки не підтримується");
    return TY_VOID;
}

bool is_pointer(Ty t) {
    return t == TY_INT_PTR || t == TY_UINT_PTR || t == TY_BOOL_PTR || t == TY_CHAR_PTR ||
           t == TY_CONST_INT_PTR || t == TY_CONST_UINT_PTR ||
           t == TY_CONST_BOOL_PTR || t == TY_CONST_CHAR_PTR || is_struct_ptr(t);
}

bool is_const_pointer(Ty t) {
    return t == TY_CONST_INT_PTR || t == TY_CONST_UINT_PTR ||
           t == TY_CONST_BOOL_PTR || t == TY_CONST_CHAR_PTR || is_const_struct_ptr(t);
}

Ty pointer_base_type(Ty t) {
    if (t == TY_INT_PTR || t == TY_CONST_INT_PTR) return TY_INT;
    if (t == TY_UINT_PTR || t == TY_CONST_UINT_PTR) return TY_UINT;
    if (t == TY_BOOL_PTR || t == TY_CONST_BOOL_PTR) return TY_BOOL;
    if (t == TY_CHAR_PTR || t == TY_CONST_CHAR_PTR) return TY_CHAR;
    error("очікувався типізований вказівник");
    return TY_VOID;
}

Ty make_pointer_type(Ty base, bool pointee_const) {
    if (base == TY_INT) return pointee_const ? TY_CONST_INT_PTR : TY_INT_PTR;
    if (base == TY_UINT) return pointee_const ? TY_CONST_UINT_PTR : TY_UINT_PTR;
    if (base == TY_BOOL) return pointee_const ? TY_CONST_BOOL_PTR : TY_BOOL_PTR;
    if (base == TY_CHAR) return pointee_const ? TY_CONST_CHAR_PTR : TY_CHAR_PTR;
    if (is_struct(base)) {
        if (pointee_const)
            return static_cast<Ty>(TY_CONST_STRUCT_PTR_BASE + struct_index(base));
        return struct_ptr_ty(struct_index(base));
    }
    error("вказівник на цей тип поки не підтримується");
    return TY_VOID;
}

bool compatible_pointer_types(Ty a, Ty b) {
    if (is_struct_ptr(a) || is_struct_ptr(b))
        return is_struct_ptr(a) && is_struct_ptr(b) && struct_index(a) == struct_index(b);
    return is_pointer(a) && is_pointer(b) && pointer_base_type(a) == pointer_base_type(b);
}

const int MAX_PARAMS = 16;

struct Func {
    char name[MAX_TEXT];
    Ty ret;
    int nparams;
    Ty params[MAX_PARAMS];
    bool imported;
    bool defined;
    int type;
    Buf code;  // тіло для секції коду
};

struct FuncType {
    int nparams;
    bool result;
};

struct Local {
    char name[MAX_TEXT];
    Ty ty;
    int index;
    int depth;
    bool is_const;
};

struct Global {
    char name[MAX_TEXT];
    Ty ty;
    int address;
    int initial;
    bool is_const;
};

struct EnumType {
    char name[MAX_TEXT];
};

struct EnumConstant {
    char name[MAX_TEXT];
    int value;
};

const int MAX_STRUCTS = 32;
const int MAX_FIELDS = 16;

// Поле структури: ім'я, тип і зміщення від початку (вже з вирівнюванням).
struct Field {
    char name[MAX_TEXT];
    Ty ty;
    int offset;
};

struct StructType {
    char name[MAX_TEXT];
    int nfields;
    Field fields[MAX_FIELDS];
    int size;
    int align;
    bool complete;  // false — лише оголошений неповний тип (struct Node;)
};

StructType structs[MAX_STRUCTS];
int nstructs = 0;

int find_struct(const char* name) {
    for (int i = 0; i < nstructs; ++i)
        if (same(structs[i].name, name)) return i;
    return -1;
}

// Масив - теж Ty з індексом у таблиці arrays (як структури): елемент і
// кількість. Розмір - count * sizeof(elem), вирівнювання - від елемента.
const int MAX_ARRAYS = 64;

struct ArrayType {
    Ty elem;
    int count;
};

ArrayType array_types[MAX_ARRAYS];
int narrays = 0;

bool is_array(Ty t) { return t >= TY_ARRAY_BASE && t < TY_CONST_STRUCT_PTR_BASE; }
int array_index(Ty t) { return static_cast<int>(t) - TY_ARRAY_BASE; }
Ty array_elem(Ty t) { return array_types[array_index(t)].elem; }
int array_count(Ty t) { return array_types[array_index(t)].count; }

Ty array_ty(Ty elem, int count) {
    for (int i = 0; i < narrays; ++i)
        if (array_types[i].elem == elem && array_types[i].count == count)
            return static_cast<Ty>(TY_ARRAY_BASE + i);
    if (narrays == MAX_ARRAYS) error("забагато типів масивів");
    array_types[narrays].elem = elem;
    array_types[narrays].count = count;
    return static_cast<Ty>(TY_ARRAY_BASE + narrays++);
}

Ty struct_ty(int i) { return static_cast<Ty>(TY_STRUCT_BASE + i); }
Ty struct_ptr_ty(int i) { return static_cast<Ty>(TY_STRUCT_PTR_BASE + i); }

int struct_index(Ty t) {
    if (is_const_struct_ptr(t)) return static_cast<int>(t) - TY_CONST_STRUCT_PTR_BASE;
    if (is_struct_ptr(t)) return static_cast<int>(t) - TY_STRUCT_PTR_BASE;
    return static_cast<int>(t) - TY_STRUCT_BASE;
}

// Розмір і вирівнювання як у Stage 0 (src/types.hpp): int і вказівник - 4,
// bool і char - 1, структура - свої size/align.
int size_of(Ty t) {
    if (is_array(t)) return array_count(t) * size_of(array_elem(t));
    if (is_struct(t)) return structs[struct_index(t)].size;
    if (is_struct_ptr(t)) return 4;
    if (t == TY_BOOL || t == TY_CHAR) return 1;
    return 4;
}

int align_of(Ty t) {
    if (is_array(t)) return align_of(array_elem(t));
    if (is_struct(t)) return structs[struct_index(t)].align;
    if (is_struct_ptr(t)) return 4;
    if (t == TY_BOOL || t == TY_CHAR) return 1;
    return 4;
}

int field_index(int si, const char* name) {
    for (int i = 0; i < structs[si].nfields; ++i)
        if (same(structs[si].fields[i].name, name)) return i;
    return -1;
}

const int MAX_FUNCS = 256;
const int MAX_TYPES = 64;
const int MAX_LOCALS = 256;
const int MAX_GLOBALS = 256;
const int MAX_ENUM_TYPES = 32;
const int MAX_GLOBAL_INIT = 256;  // елементів у глобальному ініціалізаторі масиву
const int MAX_ENUM_CONSTANTS = 256;
const int MAX_SWITCH_CASES = 64;
// Глобальні дані лежать у лінійній пам'яті від адреси 4; стек росте вниз і
// не заходить нижче STACK_MIN_ADDRESS. Структури в глобальних змінних
// займають свій розмір, тож межа - стала, а не 4 + nglobals * 4.
const int GLOBAL_DATA_MAX = 262144;
int global_bytes = 0;
char* gdata = nullptr;
// Рядкові літерали: унікальні байти лежать у пулі, у модулі вони йдуть
// окремим сегментом даних за адресою STR_BASE — вище глобальних, нижче
// резерву стека. Однакові літерали ділять одну копію, як у Stage 0.
const int STR_BASE = 4 + GLOBAL_DATA_MAX;
const int STR_POOL_MAX = 32768;
const int MAX_STRINGS = 512;
const int STACK_MIN_ADDRESS = STR_BASE + STR_POOL_MAX;
const int HEAP_START = STACK_MIN_ADDRESS + 4;  // STACK_MIN_ADDRESS має залишок 4 за модулем 8
const int HEAP_NEW_TAG = 1262698496;
const int HEAP_FREE_TAG = 1262702318;
int heap_byte_count_local = 0;
int heap_pointer_local = 0;
int heap_allocation_kind = 0;
const int MEMORY_PAGES = 64;
const int STACK_TOP = MEMORY_PAGES * 65536;
char str_pool[STR_POOL_MAX];
int str_pool_len = 0;
int str_off[MAX_STRINGS];
int str_size[MAX_STRINGS];
int nstrings = 0;

bool bytes_equal(const char* a, const char* b, int len) {
    for (int i = 0; i < len; ++i)
        if (a[i] != b[i]) return false;
    return true;
}

// Номер літералу в таблиці; однакові байти — та сама копія.
int add_string(const char* bytes, int len) {
    for (int i = 0; i < nstrings; ++i)
        if (str_size[i] == len && bytes_equal(str_pool + str_off[i], bytes, len)) return i;
    if (nstrings == MAX_STRINGS) error("забагато рядкових літералів");
    if (str_pool_len + len + 1 > STR_POOL_MAX) error("рядкові літерали не вміщуються в дані");
    int off = str_pool_len;
    for (int i = 0; i < len; ++i) str_pool[off + i] = bytes[i];
    str_pool[off + len] = 0;
    str_pool_len = off + len + 1;
    str_off[nstrings] = off;
    str_size[nstrings] = len;
    ++nstrings;
    return nstrings - 1;
}
const int MAX_LOOPS = 32;

Func funcs[MAX_FUNCS];
int nfuncs = 0;
bool seen_own = false;  // імпорти мають іти до першої власної функції: вони перші в нумерації
Global globals[MAX_GLOBALS];
int nglobals = 0;
EnumType enum_types[MAX_ENUM_TYPES];
int nenum_types = 0;
EnumConstant enum_constants[MAX_ENUM_CONSTANTS];
int nenum_constants = 0;
FuncType types[MAX_TYPES];
int ntypes = 0;

Local locals[MAX_LOCALS];
int nlocals = 0;
int next_index = 0;  // кількість слотів кадру для параметрів і змінних
int scope_depth = 0;
const int MAX_WASM_TEMPS = 1024;
int wasm_temp_base = 0;
int wasm_temp_count = 0;
int frame_base_local = 0;
int function_return_label = 0;

// Мітки break/continue як абсолютна глибина блоку; br бере відносну.
int brk_label[MAX_LOOPS];  // стек найближчих циклів і switch для break
int cont_label[MAX_LOOPS]; // лише цикли для continue
int nbreaks = 0;
int nloops = 0;
int depth = 0;

Func* fn = nullptr;  // функція, яку зараз компілюємо
Buf* code = nullptr;

int type_index(int nparams, bool result) {
    for (int i = 0; i < ntypes; ++i)
        if (types[i].nparams == nparams && types[i].result == result) return i;
    if (ntypes == MAX_TYPES) error("забагато типів функцій");
    types[ntypes].nparams = nparams;
    types[ntypes].result = result;
    return ntypes++;
}

int find_func(const char* name) {
    for (int i = 0; i < nfuncs; ++i)
        if (same(funcs[i].name, name)) return i;
    return -1;
}

int find_global(const char* name) {
    for (int i = 0; i < nglobals; ++i)
        if (same(globals[i].name, name)) return i;
    return -1;
}

int find_enum_type(const char* name) {
    for (int i = 0; i < nenum_types; ++i)
        if (same(enum_types[i].name, name)) return i;
    return -1;
}

int find_enum_constant(const char* name) {
    for (int i = 0; i < nenum_constants; ++i)
        if (same(enum_constants[i].name, name)) return i;
    return -1;
}

Local* find_local(const char* name) {
    for (int i = nlocals - 1; i >= 0; --i)
        if (same(locals[i].name, name)) return &locals[i];
    return nullptr;
}

Local* add_local(const char* name, Ty ty, bool is_const) {
    for (int i = nlocals - 1; i >= 0 && locals[i].depth == scope_depth; --i)
        if (name[0] && same(locals[i].name, name)) error("змінну вже оголошено в цій області");
    if (nlocals == MAX_LOCALS) error("забагато змінних");
    Local* l = &locals[nlocals++];
    copy_str(l->name, name, MAX_TEXT);
    l->ty = ty;
    l->index = next_index;
    int slots = (size_of(ty) + 3) / 4;
    if (slots < 1) slots = 1;
    next_index += slots;
    l->depth = scope_depth;
    l->is_const = is_const;
    return l;
}

int alloc_temp() {
    if (wasm_temp_count == MAX_WASM_TEMPS) error("забагато тимчасових значень");
    return wasm_temp_base + wasm_temp_count++;
}

void open_scope() { scope_depth++; }

void close_scope() {
    while (nlocals > 0 && locals[nlocals - 1].depth == scope_depth) nlocals--;
    scope_depth--;
}

bool at_type() {
    return is("const") || is("int") || is("unsigned") || is("bool") || is("char") || is("void") ||
           is("struct") ||
           (cur.kind == IDENT && (find_enum_type(cur.text) >= 0 || find_struct(cur.text) >= 0));
}

Ty parse_type(bool* object_const) {
    bool qualified = accept("const");
    Ty base;
    if (accept("unsigned")) {
        accept("int");
        base = TY_UINT;
    }
    else if (accept("int")) base = TY_INT;
    else if (accept("bool")) base = TY_BOOL;
    else if (accept("char")) base = TY_CHAR;
    else if (accept("void")) base = TY_VOID;
    else if (cur.kind == IDENT && find_enum_type(cur.text) >= 0) {
        advance();
        base = TY_INT;  // enum зберігається як i32; імена значень лишаються сталими.
    }
    else if (accept("struct")) {
        char sname[MAX_TEXT];
        expect_ident(sname);
        int si = find_struct(sname);
        if (si < 0) error("невідома структура");
        base = struct_ty(si);
    }
    else if (cur.kind == IDENT && find_struct(cur.text) >= 0) {
        base = struct_ty(find_struct(cur.text));
        advance();
    } else {
        error("очікувався тип");
        return TY_VOID;
    }
    if (accept("const")) {
        if (qualified) error("const повторюється в типі");
        qualified = true;
    }
    if (accept("&")) {
        if (accept("&")) error("rvalue-посилання не підтримуються");
        if (accept("*")) error("посилання на вказівник поки не підтримується");
        if (object_const) *object_const = qualified;
        return ref_of(base, qualified);
    }
    if (accept("*")) {
        if (accept("*")) error("багаторівневі вказівники поки не підтримуються");
        if (object_const) *object_const = false;
        return make_pointer_type(base, qualified);
    }
    if (object_const) *object_const = qualified;
    return base;
}

// ------------------------------------------------------------ код wasm

enum Op {
    OP_UNREACHABLE = 0x00,
    OP_BLOCK = 0x02,
    OP_LOOP = 0x03,
    OP_IF = 0x04,
    OP_ELSE = 0x05,
    OP_END = 0x0b,
    OP_BR = 0x0c,
    OP_BR_IF = 0x0d,
    OP_RETURN = 0x0f,
    OP_CALL = 0x10,
    OP_DROP = 0x1a,
    OP_LOCAL_GET = 0x20,
    OP_LOCAL_SET = 0x21,
    OP_LOCAL_TEE = 0x22,
    OP_GLOBAL_GET = 0x23,
    OP_GLOBAL_SET = 0x24,
    OP_I32_LOAD = 0x28,
    OP_I32_STORE = 0x36,
    OP_I32_CONST = 0x41,
    OP_I32_EQZ = 0x45,
    OP_I32_EQ = 0x46,
    OP_I32_NE = 0x47,
    OP_I32_LT_S = 0x48,
    OP_I32_LT_U = 0x49,
    OP_I32_GT_S = 0x4a,
    OP_I32_GT_U = 0x4b,
    OP_I32_LE_S = 0x4c,
    OP_I32_LE_U = 0x4d,
    OP_I32_GE_S = 0x4e,
    OP_I32_GE_U = 0x4f,
    OP_I32_ADD = 0x6a,
    OP_I32_SUB = 0x6b,
    OP_I32_MUL = 0x6c,
    OP_I32_DIV_S = 0x6d,
    OP_I32_DIV_U = 0x6e,
    OP_I32_REM_S = 0x6f,
    OP_I32_REM_U = 0x70,
    OP_I32_AND = 0x71,
    OP_I32_OR = 0x72,
    OP_I32_XOR = 0x73,
    OP_I32_SHL = 0x74,
    OP_I32_SHR_S = 0x75,
    OP_I32_SHR_U = 0x76,
    OP_I32_EXTEND8_S = 0xc0,
    OP_I32_LOAD8_S = 0x2c,
    OP_I32_LOAD8_U = 0x2d,
    OP_I32_STORE8 = 0x3a
};

const int BLOCK_EMPTY = 0x40;
const int BLOCK_I32 = 0x7f;

void emit(int op) { buf_byte(*code, op); }

void emit_const(int v) {
    emit(OP_I32_CONST);
    buf_sleb(*code, v);
}

void emit_local(int op, int index) {
    emit(op);
    buf_uleb(*code, static_cast<unsigned>(index));
}

void emit_i32_load() {
    emit(OP_I32_LOAD);
    buf_uleb(*code, 2u);  // вирівнювання 4 байти
    buf_uleb(*code, 0u);
}

void emit_i32_store() {
    emit(OP_I32_STORE);
    buf_uleb(*code, 2u);
    buf_uleb(*code, 0u);
}

// Поле структури: char і bool займають 1 байт (як у Stage 0), тож їх
// читає й пише байтова інструкція, а не i32.load/i32.store на 4 байти.
void emit_field_load(Ty t) {
    if (t == TY_CHAR) {
        emit(OP_I32_LOAD8_S);
        buf_uleb(*code, 0u);
        buf_uleb(*code, 0u);
    } else if (t == TY_BOOL) {
        emit(OP_I32_LOAD8_U);
        buf_uleb(*code, 0u);
        buf_uleb(*code, 0u);
    } else {
        emit_i32_load();
    }
}

void emit_field_store(Ty t) {
    if (t == TY_CHAR || t == TY_BOOL) {
        emit(OP_I32_STORE8);
        buf_uleb(*code, 0u);
        buf_uleb(*code, 0u);
    } else {
        emit_i32_store();
    }
}

void emit_wasm_global_get(int index) {
    emit(OP_GLOBAL_GET);
    buf_uleb(*code, static_cast<unsigned>(index));
}

void emit_wasm_global_set(int index) {
    emit(OP_GLOBAL_SET);
    buf_uleb(*code, static_cast<unsigned>(index));
}

const int STACK_POINTER_GLOBAL = 0;
const int HEAP_GLOBAL = 1;
const int FREE_LIST_GLOBAL = 2;

void emit_local_address(int slot) {
    emit_wasm_global_get(STACK_POINTER_GLOBAL);
    emit_const(slot * 4);
    emit(OP_I32_ADD);
}

void emit_local_load(int slot, Ty type) {
    emit_local_address(slot);
    emit_i32_load();
    if (type == TY_CHAR) emit(OP_I32_EXTEND8_S);
}

void emit_global_get(int index) {
    emit_const(globals[index].address);
    emit_i32_load();
    // char-глобальна лежить у 4-байтовому слоті, але через char* у неї пишуть
    // один байт (STORE8): читаємо зі знаковим розширенням, як і локальні.
    if (globals[index].ty == TY_CHAR) emit(OP_I32_EXTEND8_S);
}

void open_block(int op, int type) {
    emit(op);
    emit(type);
    depth++;
}

void close_block() {
    emit(OP_END);
    depth--;
}

void emit_null_check(int address_index) {
    int runtime_error = find_func("kcc_runtime_error");
    if (runtime_error < 0) error("немає імпорту kcc_runtime_error");
    emit_local(OP_LOCAL_GET, address_index);
    emit(OP_I32_EQZ);
    open_block(OP_IF, BLOCK_EMPTY);
    emit_const(3);  // Stage 0: kErrNullDeref
    emit(OP_CALL);
    buf_uleb(*code, static_cast<unsigned>(runtime_error));
    close_block();
}

void emit_runtime_error(int error_code) {
    int runtime_error = find_func("kcc_runtime_error");
    if (runtime_error < 0) error("немає імпорту kcc_runtime_error");
    emit_const(error_code);
    emit(OP_CALL);
    buf_uleb(*code, static_cast<unsigned>(runtime_error));
}

void emit_br(int op, int label) {
    emit(op);
    buf_uleb(*code, static_cast<unsigned>(depth - 1 - label));
}

void emit_heap_allocate() {
    int total_local = alloc_temp();
    int cur_local = alloc_temp();
    int prev_local = alloc_temp();
    int header_local = alloc_temp();
    int next_local = alloc_temp();
    int block_size_local = alloc_temp();
    int tail_header_local = alloc_temp();
    int tail_size_local = alloc_temp();
    int new_top_local = alloc_temp();
    int found_local = alloc_temp();

    // Заголовок має 8 байтів; повний блок вирівнюється на 8 байтів.
    emit_local(OP_LOCAL_GET, heap_byte_count_local);
    emit_const(15);
    emit(OP_I32_ADD);
    emit_const(-8);
    emit(OP_I32_AND);
    emit_local(OP_LOCAL_SET, total_local);
    emit_local(OP_LOCAL_GET, total_local);
    emit_const(16);
    emit(OP_I32_LT_U);
    open_block(OP_IF, BLOCK_EMPTY);
    emit_const(16);
    emit_local(OP_LOCAL_SET, total_local);
    close_block();

    // First-fit: вільний список упорядкований за адресою, посилання лежить
    // у першому слові payload.
    emit_wasm_global_get(FREE_LIST_GLOBAL);
    emit_local(OP_LOCAL_SET, cur_local);
    emit_const(0);
    emit_local(OP_LOCAL_SET, prev_local);
    emit_const(0);
    emit_local(OP_LOCAL_SET, found_local);
    open_block(OP_BLOCK, BLOCK_EMPTY);
    int search_end = depth - 1;
    open_block(OP_LOOP, BLOCK_EMPTY);
    int search_loop = depth - 1;

    emit_local(OP_LOCAL_GET, cur_local);
    emit(OP_I32_EQZ);
    emit_br(OP_BR_IF, search_end);

    emit_local(OP_LOCAL_GET, cur_local);
    emit_const(8);
    emit(OP_I32_SUB);
    emit_local(OP_LOCAL_SET, header_local);
    emit_local(OP_LOCAL_GET, header_local);
    emit_i32_load();
    emit_local(OP_LOCAL_SET, block_size_local);

    emit_local(OP_LOCAL_GET, block_size_local);
    emit_local(OP_LOCAL_GET, total_local);
    emit(OP_I32_GE_U);
    open_block(OP_IF, BLOCK_EMPTY);

    emit_local(OP_LOCAL_GET, cur_local);
    emit_i32_load();
    emit_local(OP_LOCAL_SET, next_local);

    // Якщо залишок щонайменше 16 байтів, він стає вільним блоком на місці
    // знайденого: порядок списку за адресою зберігається.
    emit_local(OP_LOCAL_GET, block_size_local);
    emit_local(OP_LOCAL_GET, total_local);
    emit(OP_I32_SUB);
    emit_local(OP_LOCAL_SET, tail_size_local);
    emit_local(OP_LOCAL_GET, tail_size_local);
    emit_const(16);
    emit(OP_I32_GE_U);
    open_block(OP_IF, BLOCK_EMPTY);

    emit_local(OP_LOCAL_GET, header_local);
    emit_local(OP_LOCAL_GET, total_local);
    emit(OP_I32_ADD);
    emit_local(OP_LOCAL_SET, tail_header_local);

    emit_local(OP_LOCAL_GET, tail_header_local);
    emit_local(OP_LOCAL_GET, tail_size_local);
    emit_i32_store();

    emit_local(OP_LOCAL_GET, tail_header_local);
    emit_const(4);
    emit(OP_I32_ADD);
    emit_const(HEAP_FREE_TAG);
    emit_i32_store();

    emit_local(OP_LOCAL_GET, tail_header_local);
    emit_const(8);
    emit(OP_I32_ADD);
    emit_local(OP_LOCAL_GET, next_local);
    emit_i32_store();

    emit_local(OP_LOCAL_GET, tail_header_local);
    emit_const(8);
    emit(OP_I32_ADD);
    emit_local(OP_LOCAL_SET, next_local);

    emit_local(OP_LOCAL_GET, header_local);
    emit_local(OP_LOCAL_GET, total_local);
    emit_i32_store();
    close_block();

    emit_local(OP_LOCAL_GET, prev_local);
    emit(OP_I32_EQZ);
    open_block(OP_IF, BLOCK_EMPTY);
    emit_local(OP_LOCAL_GET, next_local);
    emit_wasm_global_set(FREE_LIST_GLOBAL);
    emit(OP_ELSE);
    emit_local(OP_LOCAL_GET, prev_local);
    emit_local(OP_LOCAL_GET, next_local);
    emit_i32_store();
    close_block();

    emit_local(OP_LOCAL_GET, header_local);
    emit_const(4);
    emit(OP_I32_ADD);
    emit_const(HEAP_NEW_TAG + heap_allocation_kind);
    emit_i32_store();
    emit_local(OP_LOCAL_GET, cur_local);
    emit_local(OP_LOCAL_SET, heap_pointer_local);
    emit_const(1);
    emit_local(OP_LOCAL_SET, found_local);
    emit_br(OP_BR, search_end);
    close_block();

    emit_local(OP_LOCAL_GET, cur_local);
    emit_local(OP_LOCAL_SET, prev_local);
    emit_local(OP_LOCAL_GET, cur_local);
    emit_i32_load();
    emit_local(OP_LOCAL_SET, cur_local);
    emit_br(OP_BR, search_loop);
    close_block();
    close_block();

    // Якщо вільного блока не знайшлося — виділяємо з вершини купи.
    emit_local(OP_LOCAL_GET, found_local);
    emit(OP_I32_EQZ);
    open_block(OP_IF, BLOCK_EMPTY);
    emit_wasm_global_get(HEAP_GLOBAL);
    emit_local(OP_LOCAL_SET, header_local);
    emit_local(OP_LOCAL_GET, header_local);
    emit_local(OP_LOCAL_GET, total_local);
    emit(OP_I32_ADD);
    emit_local(OP_LOCAL_SET, new_top_local);

    emit_local(OP_LOCAL_GET, new_top_local);
    emit_wasm_global_get(STACK_POINTER_GLOBAL);
    emit(OP_I32_GT_U);
    open_block(OP_IF, BLOCK_EMPTY);
    emit_runtime_error(8);
    close_block();

    emit_local(OP_LOCAL_GET, header_local);
    emit_local(OP_LOCAL_GET, total_local);
    emit_i32_store();
    emit_local(OP_LOCAL_GET, header_local);
    emit_const(4);
    emit(OP_I32_ADD);
    emit_const(HEAP_NEW_TAG + heap_allocation_kind);
    emit_i32_store();
    emit_local(OP_LOCAL_GET, new_top_local);
    emit_wasm_global_set(HEAP_GLOBAL);
    emit_local(OP_LOCAL_GET, header_local);
    emit_const(8);
    emit(OP_I32_ADD);
    emit_local(OP_LOCAL_SET, heap_pointer_local);
    close_block();
}

void emit_heap_deallocate() {
    int header_local = alloc_temp();
    int tag_local = alloc_temp();
    int prev_local = alloc_temp();
    int next_local = alloc_temp();
    int size_local = alloc_temp();
    int prev_size_local = alloc_temp();

    // delete nullptr — порожня операція.
    emit_local(OP_LOCAL_GET, heap_pointer_local);
    emit(OP_I32_EQZ);
    emit(OP_I32_EQZ);
    open_block(OP_IF, BLOCK_EMPTY);

    // Адреса має бути вирівняним payload-блоком усередині купи.
    emit_local(OP_LOCAL_GET, heap_pointer_local);
    emit_const(HEAP_START + 8);
    emit(OP_I32_LT_U);
    emit_local(OP_LOCAL_GET, heap_pointer_local);
    emit_wasm_global_get(HEAP_GLOBAL);
    emit(OP_I32_GE_U);
    emit(OP_I32_OR);
    emit_local(OP_LOCAL_GET, heap_pointer_local);
    emit_const(7);
    emit(OP_I32_AND);
    emit_const(0);
    emit(OP_I32_NE);
    emit(OP_I32_OR);
    open_block(OP_IF, BLOCK_EMPTY);
    emit_runtime_error(5);
    close_block();

    emit_local(OP_LOCAL_GET, heap_pointer_local);
    emit_const(8);
    emit(OP_I32_SUB);
    emit_local(OP_LOCAL_SET, header_local);
    emit_local(OP_LOCAL_GET, header_local);
    emit_const(4);
    emit(OP_I32_ADD);
    emit_i32_load();
    emit_local(OP_LOCAL_SET, tag_local);

    emit_local(OP_LOCAL_GET, tag_local);
    emit_const(HEAP_FREE_TAG);
    emit(OP_I32_EQ);
    open_block(OP_IF, BLOCK_EMPTY);
    emit_runtime_error(4);
    close_block();

    emit_local(OP_LOCAL_GET, tag_local);
    emit_const(HEAP_NEW_TAG + 1);
    emit(OP_I32_NE);
    emit_local(OP_LOCAL_GET, tag_local);
    emit_const(HEAP_NEW_TAG + 2);
    emit(OP_I32_NE);
    emit(OP_I32_AND);
    open_block(OP_IF, BLOCK_EMPTY);
    emit_runtime_error(5);
    close_block();

    emit_local(OP_LOCAL_GET, tag_local);
    emit_const(HEAP_NEW_TAG + heap_allocation_kind);
    emit(OP_I32_NE);
    open_block(OP_IF, BLOCK_EMPTY);
    emit_runtime_error(6);
    close_block();

    emit_local(OP_LOCAL_GET, header_local);
    emit_const(4);
    emit(OP_I32_ADD);
    emit_const(HEAP_FREE_TAG);
    emit_i32_store();

    // Вільний список упорядкований за адресою, тож сусіди в пам'яті —
    // сусіди в списку: знаходимо місце блока між prev і next.
    emit_const(0);
    emit_local(OP_LOCAL_SET, prev_local);
    emit_wasm_global_get(FREE_LIST_GLOBAL);
    emit_local(OP_LOCAL_SET, next_local);
    open_block(OP_BLOCK, BLOCK_EMPTY);
    int search_end = depth - 1;
    open_block(OP_LOOP, BLOCK_EMPTY);
    int search_loop = depth - 1;
    emit_local(OP_LOCAL_GET, next_local);
    emit(OP_I32_EQZ);
    emit_br(OP_BR_IF, search_end);
    emit_local(OP_LOCAL_GET, next_local);
    emit_local(OP_LOCAL_GET, heap_pointer_local);
    emit(OP_I32_GE_U);
    emit_br(OP_BR_IF, search_end);
    emit_local(OP_LOCAL_GET, next_local);
    emit_local(OP_LOCAL_SET, prev_local);
    emit_local(OP_LOCAL_GET, next_local);
    emit_i32_load();
    emit_local(OP_LOCAL_SET, next_local);
    emit_br(OP_BR, search_loop);
    close_block();
    close_block();

    emit_local(OP_LOCAL_GET, header_local);
    emit_i32_load();
    emit_local(OP_LOCAL_SET, size_local);

    // Злиття з наступним: блок закінчується там, де починається next.
    emit_local(OP_LOCAL_GET, next_local);
    open_block(OP_IF, BLOCK_EMPTY);
    emit_local(OP_LOCAL_GET, heap_pointer_local);
    emit_local(OP_LOCAL_GET, size_local);
    emit(OP_I32_ADD);
    emit_local(OP_LOCAL_GET, next_local);
    emit(OP_I32_EQ);
    open_block(OP_IF, BLOCK_EMPTY);
    emit_local(OP_LOCAL_GET, size_local);
    emit_local(OP_LOCAL_GET, next_local);
    emit_const(8);
    emit(OP_I32_SUB);
    emit_i32_load();
    emit(OP_I32_ADD);
    emit_local(OP_LOCAL_SET, size_local);
    emit_local(OP_LOCAL_GET, header_local);
    emit_local(OP_LOCAL_GET, size_local);
    emit_i32_store();
    emit_local(OP_LOCAL_GET, next_local);
    emit_i32_load();
    emit_local(OP_LOCAL_SET, next_local);
    close_block();
    close_block();

    emit_local(OP_LOCAL_GET, heap_pointer_local);
    emit_local(OP_LOCAL_GET, next_local);
    emit_i32_store();

    // Злиття з попереднім: prev закінчується там, де починається блок.
    emit_local(OP_LOCAL_GET, prev_local);
    emit(OP_I32_EQZ);
    open_block(OP_IF, BLOCK_EMPTY);
    emit_local(OP_LOCAL_GET, heap_pointer_local);
    emit_wasm_global_set(FREE_LIST_GLOBAL);
    emit(OP_ELSE);
    emit_local(OP_LOCAL_GET, prev_local);
    emit_const(8);
    emit(OP_I32_SUB);
    emit_i32_load();
    emit_local(OP_LOCAL_SET, prev_size_local);
    emit_local(OP_LOCAL_GET, prev_local);
    emit_local(OP_LOCAL_GET, prev_size_local);
    emit(OP_I32_ADD);
    emit_local(OP_LOCAL_GET, heap_pointer_local);
    emit(OP_I32_EQ);
    open_block(OP_IF, BLOCK_EMPTY);
    emit_local(OP_LOCAL_GET, prev_local);
    emit_const(8);
    emit(OP_I32_SUB);
    emit_local(OP_LOCAL_GET, prev_size_local);
    emit_local(OP_LOCAL_GET, size_local);
    emit(OP_I32_ADD);
    emit_i32_store();
    emit_local(OP_LOCAL_GET, prev_local);
    emit_local(OP_LOCAL_GET, next_local);
    emit_i32_store();
    emit(OP_ELSE);
    emit_local(OP_LOCAL_GET, prev_local);
    emit_local(OP_LOCAL_GET, heap_pointer_local);
    emit_i32_store();
    close_block();
    close_block();
    close_block();
}

// Значення на стеку -> bool (0/1), якщо воно ще не bool.
void to_bool(Ty t) {
    if (t == TY_VOID) error("вираз типу void не має значення");
    if (is_struct(t)) error("структура за значенням поки не підтримується");
    if (t == TY_INT || t == TY_UINT || is_pointer(t) || t == TY_NULLPTR) {
        emit_const(0);
        emit(OP_I32_NE);
    }
}

void convert(Ty from, Ty to) {
    if (from == TY_VOID) error("вираз типу void не має значення");
    if (is_struct(from) || is_struct(to)) error("структура за значенням поки не підтримується");
    if (is_reference(from) || is_reference(to)) error("посилання не можна використати як значення");
    if (from == TY_NULLPTR) {
        if (is_pointer(to)) return;
        error("nullptr дозволено лише як вказівникове значення");
    }
    if (is_pointer(from) || is_pointer(to)) {
        if (compatible_pointer_types(from, to) &&
            (is_const_pointer(to) || !is_const_pointer(from))) return;
        if (is_pointer(from) && !is_pointer(to))
            error("вказівник не можна використовувати як число");
        error("несумісні типи вказівників або втрата const");
    }
    if ((from == TY_INT && to == TY_UINT) || (from == TY_UINT && to == TY_INT)) return;
    if (to == TY_BOOL) to_bool(from);
    else if (to == TY_CHAR) emit(OP_I32_EXTEND8_S);
}

int arith_op(const char* op) {
    switch (op[0]) {
        case '+': return OP_I32_ADD;
        case '-': return OP_I32_SUB;
        case '*': return OP_I32_MUL;
        case '/': return OP_I32_DIV_S;
        default: return OP_I32_REM_S;
    }
}

int typed_arith_op(const char* op, Ty type) {
    if (type == TY_UINT && op[0] == '/') return OP_I32_DIV_U;
    if (type == TY_UINT && op[0] == '%') return OP_I32_REM_U;
    return arith_op(op);
}

int compound_op(const char* op, Ty type) {
    if (same(op, "&=")) return OP_I32_AND;
    if (same(op, "|=")) return OP_I32_OR;
    if (same(op, "^=")) return OP_I32_XOR;
    if (same(op, "<<=")) return OP_I32_SHL;
    if (same(op, ">>=")) return type == TY_UINT ? OP_I32_SHR_U : OP_I32_SHR_S;
    return typed_arith_op(op, type);
}

Ty compound_value_type(const char* op, Ty type) {
    if (same(op, "<<=") || same(op, ">>=")) return TY_INT;
    return type == TY_UINT ? TY_UINT : TY_INT;
}

// ------------------------------------------------------------ вирази

Ty parse_assign();
Ty parse_member();
Ty array_address_expr(Ty aty, bool base_const);
// &вираз: адреса поля замість його значення (для &s->fields[i], &o.x).
bool member_address_only = false;
bool at_assign_op(const Token& t);

// Аргумент для параметра T&: адреса змінної того самого типу. Посилання
// передається далі своєю адресою; вираз, що не є змінною, відхиляється.
void emit_reference_arg(Ty ref) {
    Ty target = ref_target(ref);
    bool referent_const = is_const_reference(ref);
    // *pointer може прив'язуватися до T& лише коли pointer має сумісний T*.
    if (accept("*")) {
        if (!is_struct(target) || cur.kind != IDENT)
            error("розіменований аргумент посилання потребує вказівника на структуру");
        Local* pointer_local = find_local(cur.text);
        int pointer_global = pointer_local ? -1 : find_global(cur.text);
        Ty pointer_type = pointer_local ? pointer_local->ty :
                          pointer_global >= 0 ? globals[pointer_global].ty : TY_VOID;
        if (!is_struct_ptr(pointer_type) || struct_index(pointer_type) != struct_index(target))
            error("несумісний вказівник для структурного посилання");
        int address = alloc_temp();
        if (pointer_local) {
            advance();
            emit_local_load(pointer_local->index, pointer_local->ty);
        } else {
            if (pointer_global < 0) error("вказівник не оголошено");
            advance();
            emit_global_get(pointer_global);
        }
        emit_local(OP_LOCAL_SET, address);
        emit_null_check(address);
        emit_local(OP_LOCAL_GET, address);
        return;
    }
    // Посилання на поле чи елемент масиву: funcs[i].code, s->field, a[i].
    if (cur.kind == IDENT && nxt.kind == PUNCT &&
        (same(nxt.text, ".") || same(nxt.text, "->") || same(nxt.text, "["))) {
        Ty got;
        if (same(nxt.text, "[")) {
            Local* al = find_local(cur.text);
            int ag = al ? -1 : find_global(cur.text);
            if (!al && ag < 0) error("змінну не оголошено");
            Ty aty = al ? al->ty : globals[ag].ty;
            bool aconst = al ? al->is_const : globals[ag].is_const;
            if (!is_array(aty)) error("індекс лише для масиву");
            advance();
            if (al) emit_local_address(al->index); else emit_const(globals[ag].address);
            got = array_address_expr(aty, aconst);
        } else {
            member_address_only = true;
            got = parse_member();
            member_address_only = false;
        }
        Ty obj = is_struct_ptr(got) ? struct_ty(struct_index(got)) : pointer_base_type(got);
        if (obj != target) error("несумісний тип посилання");
        if (!referent_const && is_const_pointer(got))
            error("не можна прив'язати звичайне посилання до const-об'єкта");
        return;
    }
    if (cur.kind != IDENT || (nxt.kind == PUNCT && same(nxt.text, "(")))
        error("посилання прив'язується лише до змінної");
    Local* l = find_local(cur.text);
    if (l) {
        Ty base = is_reference(l->ty) ? ref_target(l->ty) : l->ty;
        if (base != target) error("несумісний тип посилання");
        if (!referent_const && l->is_const)
            error("не можна прив'язати звичайне посилання до const-змінної");
        advance();
        emit_local_address(l->index);
        if (is_reference(l->ty)) emit_i32_load();
        return;
    }
    int g = find_global(cur.text);
    if (g < 0) error("змінну не оголошено");
    if (globals[g].ty != target) error("несумісний тип посилання");
    if (!referent_const && globals[g].is_const)
        error("не можна прив'язати звичайне посилання до const-змінної");
    advance();
    emit_const(globals[g].address);
}

Ty parse_call(int f) {
    advance();  // ім'я
    expect("(");
    Func* callee = &funcs[f];
    int n = 0;
    if (!is(")")) {
        for (;;) {
            if (n == callee->nparams) error("забагато аргументів");
            if (is_reference(callee->params[n])) emit_reference_arg(callee->params[n]);
            else {
                Ty t = parse_assign();
                convert(t, callee->params[n]);
            }
            ++n;
            if (!accept(",")) break;
        }
    }
    expect(")");
    if (n != callee->nparams) error("замало аргументів");
    emit(OP_CALL);
    buf_uleb(*code, static_cast<unsigned>(f));
    return callee->ret;
}

Local* local_named() {
    if (cur.kind != IDENT) error("очікувалась змінна");
    Local* l = find_local(cur.text);
    if (!l) error("змінну не оголошено");
    return l;
}

int pointer_element_size(Ty pointer);

// i++ / i-- (значення — старе) і ++i / --i (значення — нове)
Ty inc_dec(Local* l, bool increment, bool prefix) {
    Ty target = is_reference(l->ty) ? ref_target(l->ty) : l->ty;
    if (l->is_const) error("не можна змінювати const-змінну");
    if (target != TY_INT && target != TY_CHAR && !is_pointer(target))
        error("++/-- лише для int, char або типізованого вказівника");
    int step = is_pointer(target) ? pointer_element_size(target) : 1;
    int address = alloc_temp();
    int old_value = prefix ? -1 : alloc_temp();
    int new_value = alloc_temp();
    emit_local_address(l->index);
    if (is_reference(l->ty)) emit_i32_load();  // адреса об'єкта, на який указує посилання
    emit_local(OP_LOCAL_TEE, address);
    if (!prefix) {
        emit_local(OP_LOCAL_GET, address);
        emit_i32_load();
        if (target == TY_CHAR) emit(OP_I32_EXTEND8_S);
        emit_local(OP_LOCAL_SET, old_value);
    }
    emit_local(OP_LOCAL_GET, address);
    emit_i32_load();
    if (target == TY_CHAR) emit(OP_I32_EXTEND8_S);
    emit_const(step);
    emit(increment ? OP_I32_ADD : OP_I32_SUB);
    if (target == TY_CHAR) convert(TY_INT, TY_CHAR);
    emit_local(OP_LOCAL_TEE, new_value);
    emit_i32_store();
    emit_local(OP_LOCAL_GET, prefix ? new_value : old_value);
    return target;
}

Ty inc_dec_global(int index, bool increment, bool prefix) {
    Global* g = &globals[index];
    if (g->is_const) error("не можна змінювати const-змінну");
    if (g->ty != TY_INT && g->ty != TY_CHAR && !is_pointer(g->ty))
        error("++/-- лише для int, char або типізованого вказівника");
    int step = is_pointer(g->ty) ? pointer_element_size(g->ty) : 1;
    int temp = alloc_temp();
    emit_global_get(index);
    emit_local(OP_LOCAL_SET, temp);
    if (!prefix) emit_local(OP_LOCAL_GET, temp);
    emit_const(g->address);
    emit_local(OP_LOCAL_GET, temp);
    emit_const(step);
    emit(increment ? OP_I32_ADD : OP_I32_SUB);
    if (g->ty == TY_CHAR) convert(TY_INT, TY_CHAR);
    emit_i32_store();
    if (prefix) emit_global_get(index);
    return g->ty;
}

// p[i]: адреса елемента з перевіркою nullptr; масштаб — розмір елемента.
int index_address(Ty pointer) {
    expect("[");
    Ty index = parse_assign();
    expect("]");
    convert(index, TY_INT);
    int element_size = pointer_element_size(pointer);
    if (element_size != 1) {
        emit_const(element_size);
        emit(OP_I32_MUL);
    }
    emit(OP_I32_ADD);
    int address = alloc_temp();
    emit_local(OP_LOCAL_SET, address);
    emit_null_check(address);
    return address;
}

Ty index_read(Ty pointer) {
    int address = index_address(pointer);
    emit_local(OP_LOCAL_GET, address);
    emit_field_load(pointer_base_type(pointer));
    return pointer_base_type(pointer);
}

// Адреса елемента масиву для присвоєння: без null-перевірки, з масштабом.
int index_address_array(Ty aty) {
    expect("[");
    Ty index = parse_assign();
    expect("]");
    convert(index, TY_INT);
    int esize = size_of(array_elem(aty));
    if (esize != 1) {
        emit_const(esize);
        emit(OP_I32_MUL);
    }
    emit(OP_I32_ADD);
    int address = alloc_temp();
    emit_local(OP_LOCAL_SET, address);
    return address;
}

Ty parse_member_from_address(Ty cur_ty, bool base_const);
void emit_struct_copy(int dst_temp, int src_temp, int size);
void emit_struct_source(Ty ty);
Ty parse_index_postfix(Ty t);

// a[i] для масиву: адреса масиву вже на стеку, cur - '['. Елемент-масив
// дає адресу вкладеного масиву, а елемент-структура — адресу об'єкта.
// Адреса елемента масиву для &a[i]: байт не читаємо, лишаємо адресу в стеку.
// &p[i]: адреса елемента за вказівником (значення вказівника вже на стеку).
Ty pointer_element_address(Ty pointer, bool base_const) {
    int address = index_address(pointer);
    emit_local(OP_LOCAL_GET, address);
    if (is_struct_ptr(pointer)) {
        if (is_const_struct_ptr(pointer))
            return static_cast<Ty>(TY_CONST_STRUCT_PTR_BASE + struct_index(pointer));
        return struct_ptr_ty(struct_index(pointer));
    }
    return make_pointer_type(pointer_base_type(pointer), base_const || is_const_pointer(pointer));
}

Ty array_address_expr(Ty aty, bool base_const) {
    Ty elem = array_elem(aty);
    int esize = size_of(elem);
    expect("[");
    Ty index = parse_assign();
    expect("]");
    convert(index, TY_INT);
    if (esize != 1) {
        emit_const(esize);
        emit(OP_I32_MUL);
    }
    emit(OP_I32_ADD);
    if (is_array(elem)) return array_address_expr(elem, base_const);
    if (is_struct(elem)) {
        if (is(".") || is("->")) {
            member_address_only = true;
            Ty member = parse_member_from_address(elem, base_const);
            member_address_only = false;
            return member;
        }
        return struct_ptr_ty(struct_index(elem));
    }
    return make_pointer_type(elem, base_const);
}

Ty array_index_expr(Ty aty, bool base_const) {
    Ty elem = array_elem(aty);
    int esize = size_of(elem);
    expect("[");
    Ty index = parse_assign();
    expect("]");
    convert(index, TY_INT);
    if (esize != 1) {
        emit_const(esize);
        emit(OP_I32_MUL);
    }
    emit(OP_I32_ADD);
    int address = alloc_temp();
    emit_local(OP_LOCAL_SET, address);
    if (is_array(elem)) {
        emit_local(OP_LOCAL_GET, address);
        if (is("[")) return array_index_expr(elem, base_const);
        return make_pointer_type(array_elem(elem), false);
    }
    if (is_struct(elem)) {
        emit_local(OP_LOCAL_GET, address);
        if (is(".") || is("->")) return parse_member_from_address(elem, base_const);
        return struct_ptr_ty(struct_index(elem));
    }
    emit_local(OP_LOCAL_GET, address);
    emit_field_load(elem);
    return elem;
}

Ty parse_primary() {
    if (cur.kind == STRING) {
        // Рядковий літерал — адреса його байтів у даних модуля, тип const char*.
        // Сусідні літерали склеюються: "ab" "cd" == "abcd", як у C++.
        char joined[MAX_STRING_LITERAL * 2];
        int jlen = 0;
        while (cur.kind == STRING) {
            if (jlen + cur.slen > MAX_STRING_LITERAL * 2 - 1) error("рядковий літерал задовгий");
            for (int i = 0; i < cur.slen; ++i) joined[jlen + i] = cur.sval[i];
            jlen += cur.slen;
            advance();
        }
        int id = add_string(joined, jlen);
        emit_const(STR_BASE + str_off[id]);
        return TY_CONST_CHAR_PTR;
    }
    if (cur.kind == NUMBER || cur.kind == CHAR) {
        bool is_unsigned = cur.kind == NUMBER && cur.unsigned_literal;
        emit_const(cur.value);
        advance();
        return is_unsigned ? TY_UINT : TY_INT;
    }
    if (accept("true")) {
        emit_const(1);
        return TY_BOOL;
    }
    if (accept("false")) {
        emit_const(0);
        return TY_BOOL;
    }
    if (accept("nullptr")) {
        emit_const(0);
        return TY_NULLPTR;
    }
    if (accept("(")) {
        Ty t = parse_assign();
        expect(")");
        return t;
    }
    if (accept("static_cast")) {
        expect("<");
        Ty target = parse_type(nullptr);
        if (is_reference(target)) error("static_cast до посилання не підтримується");
        expect(">");
        expect("(");
        Ty value = parse_assign();
        expect(")");
        convert(value, target);
        return target;
    }
    if (cur.kind == IDENT) {
        if (nxt.kind == PUNCT && (same(nxt.text, ".") || same(nxt.text, "->")))
            return parse_member();
        if (nxt.kind == PUNCT && same(nxt.text, "(")) {
            int f = find_func(cur.text);
            if (f < 0) error("функцію не оголошено");
            return parse_call(f);
        }
        Local* l = find_local(cur.text);
        if (l) {
            advance();
            if (is("++") || is("--")) {
                bool inc = is("++");
                advance();
                return inc_dec(l, inc, false);
            }
            if (is_reference(l->ty)) {
                Ty target = ref_target(l->ty);
                emit_local_address(l->index);
                emit_i32_load();  // адреса об'єкта
                emit_i32_load();  // значення за адресою
                if (target == TY_CHAR) emit(OP_I32_EXTEND8_S);
                return target;
            }
            if (is_array(l->ty)) {
                emit_local_address(l->index);
                if (is("[")) return array_index_expr(l->ty, l->is_const);
                return make_pointer_type(array_elem(l->ty), false);
            }
            emit_local_load(l->index, l->ty);
            if (is("[") && is_pointer(l->ty)) {
                if (is_struct_ptr(l->ty)) return parse_index_postfix(l->ty);
                return index_read(l->ty);
            }
            return l->ty;
        }
        int g = find_global(cur.text);
        if (g >= 0) {
            advance();
            if (is("++") || is("--")) {
                bool inc = is("++");
                advance();
                return inc_dec_global(g, inc, false);
            }
            if (is_array(globals[g].ty)) {
                emit_const(globals[g].address);
                if (is("[")) return array_index_expr(globals[g].ty, globals[g].is_const);
                return make_pointer_type(array_elem(globals[g].ty), false);
            }
            emit_global_get(g);
            if (is("[") && is_pointer(globals[g].ty)) {
                if (is_struct_ptr(globals[g].ty)) return parse_index_postfix(globals[g].ty);
                return index_read(globals[g].ty);
            }
            return globals[g].ty;
        }
        int e = find_enum_constant(cur.text);
        if (e >= 0) {
            emit_const(enum_constants[e].value);
            advance();
            return TY_INT;
        }
        error("змінну не оголошено");
    }
    error("очікувався вираз");
    return TY_VOID;
}

// Індексація будь-якого виразу-вказівника: b.data[i], p->next[i], (p + 1)[i].
Ty parse_index_postfix(Ty t) {
    while (is("[") && is_pointer(t)) {
        int address = index_address(t);
        if (is_struct_ptr(t)) {
            Ty elem = struct_ty(struct_index(t));
            emit_local(OP_LOCAL_GET, address);
            if (is(".") || is("->")) {
                t = parse_member_from_address(elem, false);
                continue;
            }
            return t;
        }
        emit_local(OP_LOCAL_GET, address);
        emit_field_load(pointer_base_type(t));
        t = pointer_base_type(t);
    }
    return t;
}

Ty parse_unary() {
    if (accept("sizeof")) {
        expect("(");
        int measured_size = 0;
        bool measured = false;

        // sizeof(type): розмір відомий без генерації коду.
        if (at_type()) {
            Ty measured_type = parse_type(nullptr);
            if (measured_type == TY_VOID)
                error("sizeof не застосовується до void");
            if (is_struct(measured_type) && !structs[struct_index(measured_type)].complete)
                error("sizeof не застосовується до неповної структури");
            measured_size = size_of(measured_type);
            measured = true;
        }

        // Рядковий літерал — масив char, включно з завершальним нулем.
        if (!measured && cur.kind == STRING) {
            int literal_length = 0;
            while (cur.kind == STRING) {
                literal_length += cur.slen;
                advance();
            }
            measured_size = literal_length + 1;
            measured = true;
        }

        // Ім'я масиву не перетворюється на вказівник у sizeof(array).
        if (!measured && cur.kind == IDENT &&
            nxt.kind == PUNCT && same(nxt.text, ")")) {
            Local* array_local = find_local(cur.text);
            if (array_local && is_array(array_local->ty)) {
                measured_size = size_of(array_local->ty);
                advance();
                measured = true;
            } else {
                int array_global = find_global(cur.text);
                if (array_global >= 0 && is_array(globals[array_global].ty)) {
                    measured_size = size_of(globals[array_global].ty);
                    advance();
                    measured = true;
                }
            }
        }

        // Для інших виразів парсимо лише тип. Згенеровані інструкції,
        // тимчасові слоти й побічний стан new/string-пулу відкочуємо:
        // sizeof не виконує свій операнд.
        if (!measured) {
            int saved_code_length = code->len;
            int saved_temp_count = wasm_temp_count;
            int saved_heap_bytes = heap_byte_count_local;
            int saved_heap_pointer = heap_pointer_local;
            int saved_heap_kind = heap_allocation_kind;
            int saved_string_length = str_pool_len;
            int saved_string_count = nstrings;

            Ty operand_type = parse_assign();
            if (operand_type == TY_VOID)
                error("sizeof потребує вираз зі значенням");
            if (is_array(operand_type)) {
                measured_size = size_of(operand_type);
            } else if (is_struct(operand_type) &&
                       !structs[struct_index(operand_type)].complete) {
                error("sizeof не застосовується до неповної структури");
            } else {
                measured_size = size_of(operand_type);
            }

            code->len = saved_code_length;
            wasm_temp_count = saved_temp_count;
            heap_byte_count_local = saved_heap_bytes;
            heap_pointer_local = saved_heap_pointer;
            heap_allocation_kind = saved_heap_kind;
            str_pool_len = saved_string_length;
            nstrings = saved_string_count;
        }

        expect(")");
        emit_const(measured_size);
        return TY_INT;
    }
    if (accept("new")) {
        Ty element = parse_type(nullptr);
        if (element == TY_VOID) error("new не для void");
        Ty pointer = make_pointer_type(element, false);
        if (pointer == TY_VOID) error("new для цього типу поки не підтримується");
        bool paren_init = false;
        bool array_new = false;
        int init_temp = -1;
        int count_temp = -1;
        if (accept("[")) {
            array_new = true;
            Ty count = parse_assign();
            expect("]");
            convert(count, TY_INT);
            count_temp = alloc_temp();
            emit_local(OP_LOCAL_SET, count_temp);

            emit_local(OP_LOCAL_GET, count_temp);
            emit_const(0);
            emit(OP_I32_LT_S);
            open_block(OP_IF, BLOCK_EMPTY);
            emit_runtime_error(7);
            close_block();

            int element_size = pointer_element_size(pointer);
            int max_count = (STACK_TOP - HEAP_START - 16) / element_size;
            emit_local(OP_LOCAL_GET, count_temp);
            emit_const(max_count);
            emit(OP_I32_GT_U);
            open_block(OP_IF, BLOCK_EMPTY);
            emit_runtime_error(8);
            close_block();
            emit_local(OP_LOCAL_GET, count_temp);
        } else {
            // new T() — нульове значення, new T(v) — зі значенням v.
            if (accept("(")) {
                paren_init = true;
                if (!is(")")) {
                    init_temp = alloc_temp();
                    convert(parse_assign(), element);
                    emit_local(OP_LOCAL_SET, init_temp);
                }
                expect(")");
            }
            emit_const(1);
        }
        emit_const(pointer_element_size(pointer));
        emit(OP_I32_MUL);
        int size_temp = alloc_temp();
        emit_local(OP_LOCAL_SET, size_temp);
        int pointer_temp = alloc_temp();
        heap_byte_count_local = size_temp;
        heap_pointer_local = pointer_temp;
        heap_allocation_kind = array_new ? 2 : 1;
        emit_heap_allocate();
        emit_local(OP_LOCAL_GET, pointer_temp);
        if (paren_init) {
            if (init_temp >= 0) {
                emit_local(OP_LOCAL_GET, pointer_temp);
                emit_local(OP_LOCAL_GET, init_temp);
                emit_field_store(element);
            } else {
                int zero_bytes = size_of(element);
                for (int k = 0; k < zero_bytes; ++k) {
                    emit_local(OP_LOCAL_GET, pointer_temp);
                    if (k != 0) { emit_const(k); emit(OP_I32_ADD); }
                    emit_const(0);
                    emit_field_store(TY_CHAR);
                }
            }
        }
        return pointer;
    }
    if (accept("&")) {
        if (cur.kind != IDENT) error("адресується лише змінна");
        if (nxt.kind == PUNCT && (same(nxt.text, ".") || same(nxt.text, "->"))) {
            member_address_only = true;
            Ty member = parse_member();
            member_address_only = false;
            if (!is_pointer(member)) error("адреса такого поля не підтримується");
            return member;
        }
        Local* local = find_local(cur.text);
        if (local && is_array(local->ty) &&
            nxt.kind == PUNCT && same(nxt.text, "[")) {
            advance();
            emit_local_address(local->index);
            return array_address_expr(local->ty, local->is_const);
        }
        // &p[i]: адреса елемента за вказівником (не масивом).
        if (local && is_pointer(local->ty) &&
            nxt.kind == PUNCT && same(nxt.text, "[")) {
            advance();
            emit_local_load(local->index, local->ty);
            return pointer_element_address(local->ty, local->is_const);
        }
        int sg = find_global(cur.text);
        if (!local && sg >= 0 && is_array(globals[sg].ty) &&
            nxt.kind == PUNCT && same(nxt.text, "[")) {
            advance();
            emit_const(globals[sg].address);
            return array_address_expr(globals[sg].ty, globals[sg].is_const);
        }
        if (!local && sg >= 0 && is_pointer(globals[sg].ty) &&
            nxt.kind == PUNCT && same(nxt.text, "[")) {
            advance();
            emit_global_get(sg);
            return pointer_element_address(globals[sg].ty, globals[sg].is_const);
        }
        if (local && is_struct(local->ty)) {
            advance();
            emit_local_address(local->index);
            return struct_ptr_ty(struct_index(local->ty));
        }
        if (!local && sg >= 0 && is_struct(globals[sg].ty)) {
            advance();
            emit_const(globals[sg].address);
            return struct_ptr_ty(struct_index(globals[sg].ty));
        }
        if (local) {
            Ty base = is_reference(local->ty) ? ref_target(local->ty) : local->ty;
            Ty pointer = make_pointer_type(base, local->is_const);
            if (pointer == TY_VOID) error("адреса такого типу поки не підтримується");
            advance();
            emit_local_address(local->index);
            if (is_reference(local->ty)) emit_i32_load();  // &посилання — адреса його об'єкта
            return pointer;
        }
        int g = find_global(cur.text);
        if (g < 0) error("змінну не оголошено");
        Global* value = &globals[g];
        Ty pointer = make_pointer_type(value->ty, value->is_const);
        if (pointer == TY_VOID)
            error("адреса глобального вказівника поки не підтримується");
        advance();
        emit_const(value->address);
        return pointer;
    }
    if (accept("*")) {
        Ty pointer_type = parse_unary();
        if (is_struct_ptr(pointer_type))
            error("структура за значенням через * поки не підтримується");
        Ty target = is_pointer(pointer_type) ? pointer_base_type(pointer_type) : TY_VOID;
        if (target == TY_VOID) error("розіменовується лише типізований вказівник");
        int address = alloc_temp();
        emit_local(OP_LOCAL_SET, address);
        emit_null_check(address);
        emit_local(OP_LOCAL_GET, address);
        emit_field_load(target);
        return target;
    }
    if (accept("-")) {
        emit_const(0);
        Ty t = parse_unary();
        convert(t, TY_INT);
        emit(OP_I32_SUB);
        return TY_INT;
    }
    if (accept("+")) {
        Ty t = parse_unary();
        convert(t, TY_INT);
        return TY_INT;
    }
    if (accept("!")) {
        Ty t = parse_unary();
        to_bool(t);
        emit(OP_I32_EQZ);
        return TY_BOOL;
    }
    if (accept("~")) {
        Ty t = parse_unary();
        Ty result_type = t == TY_UINT ? TY_UINT : TY_INT;
        convert(t, result_type);
        emit_const(-1);
        emit(OP_I32_XOR);
        return result_type;
    }
    if (is("++") || is("--")) {
        bool inc = is("++");
        advance();
        if (cur.kind != IDENT) error("очікувалась змінна");
        Local* l = find_local(cur.text);
        if (l) {
            advance();
            return inc_dec(l, inc, true);
        }
        int g = find_global(cur.text);
        if (g >= 0) {
            advance();
            return inc_dec_global(g, inc, true);
        }
        error("змінну не оголошено");
    }
    return parse_index_postfix(parse_primary());
}

// s.f і p->f: адреса поля в стеку, далі читання або присвоєння.
// База - локальна чи глобальна структура (`.`) або вказівник на структуру
// (`->`); ланцюжок `a.b.c` чи `p->f->g` іде далі тим самим шляхом.
Ty parse_member_from_address(Ty cur_ty, bool base_const) {
    for (;;) {
        if (accept(".")) {
            if (!is_struct(cur_ty)) error("'.' потребує структури");
        } else if (accept("->")) {
            if (!is_struct_ptr(cur_ty)) error("'->' потребує вказівника на структуру");
            emit_i32_load();
            int pointer_temp = alloc_temp();
            emit_local(OP_LOCAL_SET, pointer_temp);
            emit_null_check(pointer_temp);
            emit_local(OP_LOCAL_GET, pointer_temp);
        } else {
            error("очікувався '.' або '->'");
            return TY_VOID;
        }
        char field_name[MAX_TEXT];
        expect_ident(field_name);
        int si = struct_index(cur_ty);
        int fi = field_index(si, field_name);
        if (fi < 0) error("немає такого поля структури");
        if (structs[si].fields[fi].offset != 0) {
            emit_const(structs[si].fields[fi].offset);
            emit(OP_I32_ADD);
        }
        cur_ty = structs[si].fields[fi].ty;
        if (!is(".") && !is("->")) break;
    }
    if (is_array(cur_ty)) {
        if (!is("[")) return make_pointer_type(array_elem(cur_ty), false);
        Ty elem = array_elem(cur_ty);
        if (is_array(elem))
            error("вкладені масиви поля поки не підтримуються");
        if (is_struct(elem)) {
            int address = index_address_array(cur_ty);
            emit_local(OP_LOCAL_GET, address);
            if (is(".") || is("->")) return parse_member_from_address(elem, base_const);
            return struct_ptr_ty(struct_index(elem));
        }
        int address = index_address_array(cur_ty);
        if (member_address_only) {
            emit_local(OP_LOCAL_GET, address);
            return make_pointer_type(elem, base_const);
        }
        if (at_assign_op(cur)) {
            bool plain = is("=");
            int op = arith_op(cur.text);
            advance();
            int temp = alloc_temp();
            if (!plain) {
                if (elem != TY_INT && elem != TY_CHAR)
                    error("складене присвоєння через масив лише для int або char");
                emit_local(OP_LOCAL_GET, address);
                emit_field_load(elem);
            }
            convert(parse_assign(), plain ? elem : TY_INT);
            if (!plain) {
                emit(op);
                if (elem == TY_CHAR) convert(TY_INT, TY_CHAR);
            }
            emit_local(OP_LOCAL_SET, temp);
            emit_local(OP_LOCAL_GET, address);
            emit_local(OP_LOCAL_GET, temp);
            emit_field_store(elem);
            emit_local(OP_LOCAL_GET, temp);
            return elem;
        }
        emit_local(OP_LOCAL_GET, address);
        emit_field_load(elem);
        return elem;
    }
    if (is_struct(cur_ty)) {
        if (member_address_only) return struct_ptr_ty(struct_index(cur_ty));
        // fn->code = entry: ціла структура в поле через адресу ланцюжка.
        if (at_assign_op(cur)) {
            if (!same(cur.text, "=")) error("структуру можна лише присвоїти цілком");
            if (base_const) error("не можна змінювати поле const-структури");
            advance();
            int dst_temp = alloc_temp();
            emit_local(OP_LOCAL_SET, dst_temp);
            emit_struct_source(cur_ty);
            int src_temp = alloc_temp();
            emit_local(OP_LOCAL_SET, src_temp);
            emit_struct_copy(dst_temp, src_temp, size_of(cur_ty));
            return TY_VOID;
        }
        error("структура за значенням поки не підтримується");
    }
    // b.len++ / b.len--: поле-скаляр на адресі, яку вже дала ланцюжок полів.
    if (is("++") || is("--")) {
        if (base_const) error("не можна змінювати поле const-структури");
        bool inc = is("++");
        advance();
        int field_addr = alloc_temp();
        emit_local(OP_LOCAL_SET, field_addr);
        int old_value = alloc_temp();
        emit_local(OP_LOCAL_GET, field_addr);
        emit_field_load(cur_ty);
        emit_local(OP_LOCAL_SET, old_value);
        emit_local(OP_LOCAL_GET, field_addr);
        emit_local(OP_LOCAL_GET, old_value);
        emit_const(1);
        emit(inc ? OP_I32_ADD : OP_I32_SUB);
        if (cur_ty == TY_CHAR) convert(TY_INT, TY_CHAR);
        emit_field_store(cur_ty);
        emit_local(OP_LOCAL_GET, old_value);
        return cur_ty;
    }
    // Індекс елемента-масиву структур у полі: p.children[i].field.
    if (is("[") && is_struct_ptr(cur_ty)) {
        emit_field_load(cur_ty);
        int address = index_address(cur_ty);
        emit_local(OP_LOCAL_GET, address);
        Ty elem = struct_ty(struct_index(cur_ty));
        if (is(".") || is("->")) return parse_member_from_address(elem, base_const);
        return cur_ty;
    }
    // b.data[i] = v і читання b.data[i]: поле-вказівник індексується так само.
    if (is("[") && is_pointer(cur_ty)) {
        emit_field_load(cur_ty);
        int address = index_address(cur_ty);
        Ty target = pointer_base_type(cur_ty);
        if (member_address_only) {
            emit_local(OP_LOCAL_GET, address);
            return make_pointer_type(target, base_const);
        }
        if (at_assign_op(cur)) {
            if (base_const) error("не можна змінювати поле const-структури");
            char operation[MAX_TEXT];
            copy_str(operation, cur.text, MAX_TEXT);
            bool plain = same(operation, "=");
            int op = compound_op(operation, target);
            advance();
            if (!plain) {
                if (target != TY_INT && target != TY_UINT && target != TY_CHAR)
                    error("складене присвоєння підтримує лише int, unsigned і char");
                emit_local(OP_LOCAL_GET, address);
                emit_field_load(target);
            }
            convert(parse_assign(), plain ? target : compound_value_type(operation, target));
            if (!plain) {
                emit(op);
                if (target == TY_CHAR) convert(TY_INT, TY_CHAR);
            }
            int value_temp = alloc_temp();
            emit_local(OP_LOCAL_SET, value_temp);
            emit_local(OP_LOCAL_GET, address);
            emit_local(OP_LOCAL_GET, value_temp);
            emit_field_store(target);
            emit_local(OP_LOCAL_GET, value_temp);
            return target;
        }
        emit_local(OP_LOCAL_GET, address);
        emit_field_load(target);
        return target;
    }
    if (at_assign_op(cur)) {
        if (base_const) error("не можна змінювати поле const-структури");
        char operation[MAX_TEXT];
        copy_str(operation, cur.text, MAX_TEXT);
        bool plain = same(operation, "=");
        int op = compound_op(operation, cur_ty);
        advance();
        int addr_temp = alloc_temp();
        emit_local(OP_LOCAL_SET, addr_temp);
        if (!plain) {
            if (cur_ty != TY_INT && cur_ty != TY_UINT && cur_ty != TY_CHAR)
                error("складене присвоєння підтримує лише int, unsigned і char");
            emit_local(OP_LOCAL_GET, addr_temp);
            emit_field_load(cur_ty);
        }
        convert(parse_assign(), plain ? cur_ty : compound_value_type(operation, cur_ty));
        if (!plain) {
            emit(op);
            if (cur_ty == TY_CHAR) convert(TY_INT, TY_CHAR);
        }
        int value_temp = alloc_temp();
        emit_local(OP_LOCAL_SET, value_temp);
        emit_local(OP_LOCAL_GET, addr_temp);
        emit_local(OP_LOCAL_GET, value_temp);
        emit_field_store(cur_ty);
        emit_local(OP_LOCAL_GET, value_temp);
        return cur_ty;
    }
    if (member_address_only) return make_pointer_type(cur_ty, base_const);
    emit_field_load(cur_ty);
    return cur_ty;

}

Ty parse_member() {

    char name[MAX_TEXT];
    copy_str(name, cur.text, MAX_TEXT);
    advance();
    Ty cur_ty;
    bool base_const = false;
    Local* l = find_local(name);
    if (l) {
        if (is_struct_ref(l->ty) || is_const_struct_ref(l->ty)) {
            base_const = is_const_struct_ref(l->ty);
            emit_local_address(l->index);
            emit_i32_load();  // адреса об'єкта, на який указує посилання
            cur_ty = ref_target(l->ty);
        } else {
            if (!is_struct(l->ty) && !is_struct_ptr(l->ty))
                error("поле лише в структури або вказівника на структуру");
            emit_local_address(l->index);
            cur_ty = l->ty;
            if (l->is_const || is_const_struct_ptr(l->ty)) base_const = true;
        }
    } else {
        int g = find_global(name);
        if (g < 0) error("змінну не оголошено");
        if (!is_struct(globals[g].ty) && !is_struct_ptr(globals[g].ty))
            error("поле лише в структури або вказівника на структуру");
        emit_const(globals[g].address);
        cur_ty = globals[g].ty;
        if (globals[g].is_const || is_const_struct_ptr(globals[g].ty)) base_const = true;
    }
    return parse_member_from_address(cur_ty, base_const);
}
Ty parse_mul() {
    Ty t = parse_unary();
    while (is("*") || is("/") || is("%")) {
        char operation[MAX_TEXT];
        copy_str(operation, cur.text, MAX_TEXT);
        advance();
        Ty right = parse_unary();
        Ty result_type = (t == TY_UINT || right == TY_UINT) ? TY_UINT : TY_INT;
        convert(t, result_type);
        convert(right, result_type);
        emit(typed_arith_op(operation, result_type));
        t = result_type;
    }
    return t;
}

int pointer_element_size(Ty pointer) {
    if (is_struct_ptr(pointer)) return size_of(struct_ty(struct_index(pointer)));
    Ty base = pointer_base_type(pointer);
    if (base == TY_INT || base == TY_UINT) return 4;
    if (base == TY_BOOL || base == TY_CHAR) return 1;
    error("арифметика потребує типізованого вказівника");
    return 0;
}

Ty parse_add() {
    Ty t = parse_mul();
    while (is("+") || is("-")) {
        int op = arith_op(cur.text);
        advance();
        Ty right = parse_mul();

        if (is_pointer(t)) {
            int element_size = pointer_element_size(t);
            if (is_pointer(right)) {
                if (op != OP_I32_SUB)
                    error("неприпустиме додавання двох вказівників");
                if (!compatible_pointer_types(t, right))
                    error("несумісні типи вказівників для віднімання");
                emit(OP_I32_SUB);
                if (element_size != 1) {
                    emit_const(element_size);
                    emit(OP_I32_DIV_S);
                }
                t = TY_INT;
                continue;
            }
            if (right == TY_NULLPTR)
                error("nullptr не бере участі в арифметиці вказівників");
            convert(right, TY_INT);
            emit_const(element_size);
            emit(OP_I32_MUL);
            emit(op);
            continue;
        }

        if (is_pointer(right)) {
            if (op != OP_I32_ADD)
                error("ціле число не можна віднімати від вказівника");
            if (t == TY_NULLPTR)
                error("nullptr не бере участі в арифметиці вказівників");
            convert(t, TY_INT);
            int pointer_value = alloc_temp();
            emit_local(OP_LOCAL_SET, pointer_value);
            emit_const(pointer_element_size(right));
            emit(OP_I32_MUL);
            emit_local(OP_LOCAL_GET, pointer_value);
            emit(OP_I32_ADD);
            t = right;
            continue;
        }

        if (t == TY_NULLPTR || right == TY_NULLPTR)
            error("nullptr не бере участі в арифметиці вказівників");
        Ty result_type = (t == TY_UINT || right == TY_UINT) ? TY_UINT : TY_INT;
        convert(t, result_type);
        convert(right, result_type);
        emit(op);
        t = result_type;
    }
    return t;
}

Ty parse_shift() {
    Ty t = parse_add();
    while (is("<<") || is(">>")) {
        bool left_shift = is("<<");
        advance();
        Ty right = parse_add();
        Ty result_type = t == TY_UINT ? TY_UINT : TY_INT;
        convert(t, result_type);
        convert(right, TY_INT);
        emit(left_shift ? OP_I32_SHL : result_type == TY_UINT ? OP_I32_SHR_U : OP_I32_SHR_S);
        t = result_type;
    }
    return t;
}

Ty parse_rel() {
    Ty t = parse_shift();
    while (is("<") || is(">") || is("<=") || is(">=")) {
        char operation[MAX_TEXT];
        copy_str(operation, cur.text, MAX_TEXT);
        advance();
        Ty right = parse_shift();
        // Порівняння адрес (як у Stage 0): сумісні вказівники або nullptr,
        // беззнакове порівняння, без convert у число.
        bool addresses = is_pointer(t) || is_pointer(right) ||
                         t == TY_NULLPTR || right == TY_NULLPTR;
        if (addresses) {
            bool compatible = t == right || compatible_pointer_types(t, right) ||
                (t == TY_NULLPTR && is_pointer(right)) ||
                (right == TY_NULLPTR && is_pointer(t));
            if (!compatible) error("несумісні типи вказівників");
        }
        bool unsigned_compare = addresses || t == TY_UINT || right == TY_UINT;
        Ty compare_type = unsigned_compare ? TY_UINT : TY_INT;
        if (!addresses) {
            convert(t, compare_type);
            convert(right, compare_type);
        }
        int op = same(operation, "<") ? (unsigned_compare ? OP_I32_LT_U : OP_I32_LT_S) :
                 same(operation, ">") ? (unsigned_compare ? OP_I32_GT_U : OP_I32_GT_S) :
                 same(operation, "<=") ? (unsigned_compare ? OP_I32_LE_U : OP_I32_LE_S) :
                 (unsigned_compare ? OP_I32_GE_U : OP_I32_GE_S);
        emit(op);
        t = TY_BOOL;
    }
    return t;
}

Ty parse_eq() {
    Ty t = parse_rel();
    while (is("==") || is("!=")) {
        int op = is("==") ? OP_I32_EQ : OP_I32_NE;
        advance();
        Ty right = parse_rel();
        if (is_pointer(t) || is_pointer(right) || t == TY_NULLPTR || right == TY_NULLPTR) {
            bool compatible = t == right || compatible_pointer_types(t, right) ||
                (t == TY_NULLPTR && is_pointer(right)) ||
                (right == TY_NULLPTR && is_pointer(t));
            if (!compatible) error("несумісні типи вказівників");
        } else {
            convert(t, TY_INT);
            convert(right, TY_INT);
        }
        emit(op);
        t = TY_BOOL;
    }
    return t;
}

Ty parse_bit_and() {
    Ty t = parse_eq();
    while (accept("&")) {
        Ty right = parse_eq();
        Ty result_type = (t == TY_UINT || right == TY_UINT) ? TY_UINT : TY_INT;
        convert(t, result_type);
        convert(right, result_type);
        emit(OP_I32_AND);
        t = result_type;
    }
    return t;
}

Ty parse_bit_xor() {
    Ty t = parse_bit_and();
    while (accept("^")) {
        Ty right = parse_bit_and();
        Ty result_type = (t == TY_UINT || right == TY_UINT) ? TY_UINT : TY_INT;
        convert(t, result_type);
        convert(right, result_type);
        emit(OP_I32_XOR);
        t = result_type;
    }
    return t;
}

Ty parse_bit_or() {
    Ty t = parse_bit_xor();
    while (accept("|")) {
        Ty right = parse_bit_xor();
        Ty result_type = (t == TY_UINT || right == TY_UINT) ? TY_UINT : TY_INT;
        convert(t, result_type);
        convert(right, result_type);
        emit(OP_I32_OR);
        t = result_type;
    }
    return t;
}

// a && b: якщо a хибне, b не обчислюється.
Ty parse_and() {
    Ty t = parse_bit_or();
    while (accept("&&")) {
        to_bool(t);
        open_block(OP_IF, BLOCK_I32);
        to_bool(parse_bit_or());
        emit(OP_ELSE);
        emit_const(0);
        close_block();
        t = TY_BOOL;
    }
    return t;
}

Ty parse_or() {
    Ty t = parse_and();
    while (accept("||")) {
        to_bool(t);
        open_block(OP_IF, BLOCK_I32);
        emit_const(1);
        emit(OP_ELSE);
        to_bool(parse_and());
        close_block();
        t = TY_BOOL;
    }
    return t;
}

// c ? a : b: умова обчислюється один раз, гілки лишають на стеку i32.
// Тип результату — спільний для обох гілок: числа стають int (bool, якщо
// обидві bool), вказівники мусять мати ту саму базу; nullptr підходить до
// будь-якого вказівника.
Ty parse_conditional() {
    Ty cond = parse_or();
    if (!accept("?")) return cond;
    to_bool(cond);
    open_block(OP_IF, BLOCK_I32);
    Ty then_type = parse_assign();
    expect(":");
    emit(OP_ELSE);
    Ty else_type = parse_assign();
    close_block();
    if (then_type == TY_VOID || else_type == TY_VOID)
        error("гілка ?: не має значення");
    if (is_pointer(then_type) || is_pointer(else_type)) {
        if (then_type == TY_NULLPTR && is_pointer(else_type)) return else_type;
        if (else_type == TY_NULLPTR && is_pointer(then_type)) return then_type;
        if (!is_pointer(then_type) || !is_pointer(else_type) ||
            !compatible_pointer_types(then_type, else_type))
            error("гілки ?: мають несумісні типи вказівників");
        if (is_const_pointer(then_type) || is_const_pointer(else_type))
            return make_pointer_type(pointer_base_type(then_type), true);
        return then_type;
    }
    if (then_type == TY_NULLPTR || else_type == TY_NULLPTR) return TY_NULLPTR;
    if (then_type == TY_BOOL && else_type == TY_BOOL) return TY_BOOL;
    if (then_type == TY_UINT || else_type == TY_UINT) return TY_UINT;
    return TY_INT;
}

bool at_assign_op(const Token& t) {
    if (t.kind != PUNCT) return false;
    return same(t.text, "=") || same(t.text, "+=") || same(t.text, "-=") || same(t.text, "*=") ||
           same(t.text, "/=") || same(t.text, "%=") || same(t.text, "&=") || same(t.text, "|=") ||
           same(t.text, "^=") || same(t.text, "<<=") || same(t.text, ">>=");
}

// x = v, x += v ...: значення присвоєння лишається на стеку (local.tee).

// Присвоєння структури цілком: a = b. Адреса джерела вже в temp src_temp,
// адреса цілі — у dst_temp; копіюємо побайтно (size відомий на компіляції).
void emit_struct_copy(int dst_temp, int src_temp, int size) {
    for (int i = 0; i < size; ++i) {
        emit_local(OP_LOCAL_GET, dst_temp);
        emit_const(i);
        emit(OP_I32_ADD);
        emit_local(OP_LOCAL_GET, src_temp);
        emit_const(i);
        emit(OP_I32_ADD);
        emit(OP_I32_LOAD8_S);
        buf_uleb(*code, 0u);
        buf_uleb(*code, 0u);
        emit(OP_I32_STORE8);
        buf_uleb(*code, 0u);
        buf_uleb(*code, 0u);
    }
}

// Джерело присвоєння структури — лише змінна того самого типу структури.
void emit_struct_source(Ty ty) {
    if (cur.kind != IDENT) error("структуру можна лише присвоїти зі змінної");
    Local* src = find_local(cur.text);
    if (src) {
        if (src->ty != ty) error("несумісний тип структури");
        advance();
        emit_local_address(src->index);
        return;
    }
    int g = find_global(cur.text);
    if (g < 0) error("змінну не оголошено");
    if (globals[g].ty != ty) error("несумісний тип структури");
    advance();
    emit_const(globals[g].address);
}

Ty parse_assign() {
    if (cur.kind == IDENT && at_assign_op(nxt)) {
        Local* l = find_local(cur.text);
        if (l && is_struct(l->ty)) {
            if (l->is_const) error("не можна змінювати const-змінну");
            if (!same(nxt.text, "=")) error("структуру можна лише присвоїти цілком");
            advance();
            advance();
            emit_struct_source(l->ty);
            int src_temp = alloc_temp();
            emit_local(OP_LOCAL_SET, src_temp);
            emit_local_address(l->index);
            int dst_temp = alloc_temp();
            emit_local(OP_LOCAL_SET, dst_temp);
            emit_struct_copy(dst_temp, src_temp, size_of(l->ty));
            return TY_VOID;
        }
        if (l && is_reference(l->ty)) {
            if (l->is_const) error("не можна змінювати const-змінну");
            Ty target = ref_target(l->ty);
            advance();
            char operation[MAX_TEXT];
            copy_str(operation, cur.text, MAX_TEXT);
            bool plain = same(operation, "=");
            int op = compound_op(operation, target);
            advance();
            int address = alloc_temp();
            int value_temp = alloc_temp();
            emit_local_address(l->index);
            emit_i32_load();  // адреса об'єкта, на який указує посилання
            emit_local(OP_LOCAL_SET, address);
            if (!plain) {
                if (target != TY_INT && target != TY_UINT && target != TY_CHAR)
                    error("складене присвоєння підтримує лише int, unsigned і char");
                emit_local(OP_LOCAL_GET, address);
                emit_i32_load();
                if (target == TY_CHAR) emit(OP_I32_EXTEND8_S);
            }
            convert(parse_assign(), plain ? target : compound_value_type(operation, target));
            if (!plain) {
                emit(op);
                if (target == TY_CHAR) convert(TY_INT, TY_CHAR);
            }
            emit_local(OP_LOCAL_SET, value_temp);
            emit_local(OP_LOCAL_GET, address);
            emit_local(OP_LOCAL_GET, value_temp);
            emit_i32_store();
            emit_local(OP_LOCAL_GET, value_temp);
            return target;
        }
        if (l) {
            if (l->is_const) error("не можна змінювати const-змінну");
            advance();
            char operation[MAX_TEXT];
            copy_str(operation, cur.text, MAX_TEXT);
            bool plain = same(operation, "=");
            int op = compound_op(operation, l->ty);
            advance();
            int value_temp = alloc_temp();
            if (!plain && is_pointer(l->ty)) {
                // p += n / p -= n: крок масштабується розміром елемента.
                if (!same(operation, "+=") && !same(operation, "-="))
                    error("з вказівником можна лише += і -=");
                emit_local_load(l->index, l->ty);
                convert(parse_assign(), TY_INT);
                emit_const(pointer_element_size(l->ty));
                emit(OP_I32_MUL);
                emit(op);
                emit_local(OP_LOCAL_SET, value_temp);
                emit_local_address(l->index);
                emit_local(OP_LOCAL_GET, value_temp);
                emit_i32_store();
                emit_local(OP_LOCAL_GET, value_temp);
                return l->ty;
            }
            if (!plain) {
                if (l->ty != TY_INT && l->ty != TY_UINT &&
                    l->ty != TY_CHAR && l->ty != TY_BOOL)
                    error("складене присвоєння підтримує лише int, unsigned, char і bool");
                emit_local_load(l->index, l->ty);
                if (l->ty == TY_BOOL) convert(TY_BOOL, TY_INT);
            }
            convert(parse_assign(), plain ? l->ty : compound_value_type(operation, l->ty));
            if (!plain) {
                emit(op);
                if (l->ty == TY_CHAR) convert(TY_INT, TY_CHAR);
                if (l->ty == TY_BOOL) convert(TY_INT, TY_BOOL);
            }
            emit_local(OP_LOCAL_SET, value_temp);
            emit_local_address(l->index);
            emit_local(OP_LOCAL_GET, value_temp);
            emit_i32_store();
            emit_local(OP_LOCAL_GET, value_temp);
            return l->ty;
        }
        int g = find_global(cur.text);
        if (g >= 0 && is_struct(globals[g].ty)) {
            if (globals[g].is_const) error("не можна змінювати const-змінну");
            if (!same(nxt.text, "=")) error("структуру можна лише присвоїти цілком");
            Ty sty = globals[g].ty;
            advance();
            advance();
            emit_struct_source(sty);
            int src_temp = alloc_temp();
            emit_local(OP_LOCAL_SET, src_temp);
            emit_const(globals[g].address);
            int dst_temp = alloc_temp();
            emit_local(OP_LOCAL_SET, dst_temp);
            emit_struct_copy(dst_temp, src_temp, size_of(sty));
            return TY_VOID;
        }
        if (g >= 0) {
            Global* v = &globals[g];
            if (v->is_const) error("не можна змінювати const-змінну");
            advance();
            char operation[MAX_TEXT];
            copy_str(operation, cur.text, MAX_TEXT);
            bool plain = same(operation, "=");
            int op = compound_op(operation, v->ty);
            advance();
            if (!plain && is_pointer(v->ty)) {
                if (!same(operation, "+=") && !same(operation, "-="))
                    error("з вказівником можна лише += і -=");
                emit_const(v->address);
                emit_global_get(g);
                convert(parse_assign(), TY_INT);
                emit_const(pointer_element_size(v->ty));
                emit(OP_I32_MUL);
                emit(op);
                emit_i32_store();
                emit_global_get(g);
                return v->ty;
            }
            emit_const(v->address);
            if (!plain) {
                if (v->ty != TY_INT && v->ty != TY_UINT && v->ty != TY_CHAR)
                    error("складене присвоєння підтримує лише int, unsigned і char");
                emit_global_get(g);
            }
            convert(parse_assign(), plain ? v->ty : compound_value_type(operation, v->ty));
            if (!plain) {
                emit(op);
                if (v->ty == TY_CHAR) convert(TY_INT, TY_CHAR);
            }
            emit_i32_store();
            emit_global_get(g);
            return v->ty;
        }
        error("змінну не оголошено");
    }
    return parse_conditional();
}

void parse_expr_stmt() {
    // Відділяємо *p = value; від звичайних виразів, що починаються з *p.
    if (is("*") && nxt.kind == IDENT && at_assign_op(after_nxt)) {
        advance();  // *
        Ty pointer = parse_unary();
        if (!is_pointer(pointer)) error("операція потребує типізованого вказівника");
        if (is_const_pointer(pointer)) error("не можна змінювати дані через const-вказівник");
        Ty target = pointer_base_type(pointer);

        int address = alloc_temp();
        emit_local(OP_LOCAL_SET, address);
        emit_null_check(address);
        bool plain = is("=");
        int op = arith_op(cur.text);
        advance();
        int temp = alloc_temp();
        if (!plain) {
            if (target != TY_INT && target != TY_CHAR)
                error("складене присвоєння через вказівник лише для int або char");
            emit_local(OP_LOCAL_GET, address);
            emit_field_load(target);
        }
        convert(parse_assign(), plain ? target : TY_INT);
        if (!plain) {
            emit(op);
            if (target == TY_CHAR) convert(TY_INT, TY_CHAR);
        }
        emit_local(OP_LOCAL_SET, temp);
        emit_local(OP_LOCAL_GET, address);
        emit_local(OP_LOCAL_GET, temp);
        emit_field_store(target);
        return;
    }
    // p[i] = value: індексація на початку інструкції — лише присвоєння.
    if (cur.kind == IDENT && nxt.kind == PUNCT && same(nxt.text, "[")) {
        Local* l = find_local(cur.text);
        int g = -1;
        if (!l) g = find_global(cur.text);
        Ty pointer = l ? l->ty : (g >= 0 ? globals[g].ty : TY_VOID);
        if (is_array(pointer) && is_struct(array_elem(pointer))) {
            advance();
            if (l) emit_local_address(l->index); else emit_const(globals[g].address);
            bool base_const = l ? l->is_const : globals[g].is_const;
            Ty result = array_index_expr(pointer, base_const);
            if (result != TY_VOID) emit(OP_DROP);
            return;
        }
        if (is_struct_ptr(pointer)) {
            advance();
            if (l) emit_local_load(l->index, l->ty); else emit_global_get(g);
            int address = index_address(pointer);
            emit_local(OP_LOCAL_GET, address);
            Ty elem = struct_ty(struct_index(pointer));
            if (is(".") || is("->")) {
                Ty result = parse_member_from_address(elem, false);
                if (result != TY_VOID) emit(OP_DROP);
                return;
            }
            error("індексований елемент-структуру треба використовувати через поле");
        }
        if (is_array(pointer) && !is_struct(array_elem(pointer))) {
            Ty elem = array_elem(pointer);
            advance();
            if (l) emit_local_address(l->index); else emit_const(globals[g].address);
            int address = index_address_array(pointer);
            // pnames[n][0] = v: вкладені виміри масиву — далі тим самим шляхом.
            while (is_array(elem) && is("[")) {
                emit_local(OP_LOCAL_GET, address);
                address = index_address_array(elem);
                elem = array_elem(elem);
            }
            if (is_array(elem) || is_struct(elem))
                error("присвоєння елементу такого масиву поки не підтримується");
            if (!at_assign_op(cur))
                error("індексований вираз на початку інструкції буває лише присвоєнням");
            bool plain = is("=");
            int op = arith_op(cur.text);
            advance();
            int temp = alloc_temp();
            if (!plain) {
                if (elem != TY_INT && elem != TY_CHAR)
                    error("складене присвоєння через масив лише для int або char");
                emit_local(OP_LOCAL_GET, address);
                emit_field_load(elem);
            }
            convert(parse_assign(), plain ? elem : TY_INT);
            if (!plain) {
                emit(op);
                if (elem == TY_CHAR) convert(TY_INT, TY_CHAR);
            }
            emit_local(OP_LOCAL_SET, temp);
            emit_local(OP_LOCAL_GET, address);
            emit_local(OP_LOCAL_GET, temp);
            emit_field_store(elem);
            return;
        }
        if (is_pointer(pointer) && !is_struct_ptr(pointer)) {
            advance();
            if (l) emit_local_load(l->index, l->ty);
            else emit_global_get(g);
            int address = index_address(pointer);
            if (is_const_pointer(pointer))
                error("не можна змінювати дані через const-вказівник");
            if (!at_assign_op(cur))
                error("індексований вираз на початку інструкції буває лише присвоєнням");
            Ty target = pointer_base_type(pointer);
            bool plain = is("=");
            int op = arith_op(cur.text);
            advance();
            int temp = alloc_temp();
            if (!plain) {
                if (target != TY_INT && target != TY_CHAR)
                    error("складене присвоєння через вказівник лише для int або char");
                emit_local(OP_LOCAL_GET, address);
                emit_field_load(target);
            }
            convert(parse_assign(), plain ? target : TY_INT);
            if (!plain) {
                emit(op);
                if (target == TY_CHAR) convert(TY_INT, TY_CHAR);
            }
            emit_local(OP_LOCAL_SET, temp);
            emit_local(OP_LOCAL_GET, address);
            emit_local(OP_LOCAL_GET, temp);
            emit_field_store(target);
            return;
        }
    }
    Ty t = parse_assign();
    if (t != TY_VOID) emit(OP_DROP);
}

// ------------------------------------------------------------ інструкції

void parse_stmt();
void parse_switch();

// Сталий обчислювач оголошено нижче, але межі масивів також використовують
// арифметичні вирази на кшталт MAX_STRING_LITERAL * 2.
int parse_global_const_add();

// int a = 1, b; — локалі wasm; без значення змінна дістає 0 (і в циклі теж).
// Межа масиву — додатний цілий сталий вираз.
int parse_array_bound() {
    expect("[");
    int n = parse_global_const_add();
    expect("]");
    if (n <= 0) error("межа масиву має бути додатною");
    return n;
}

void parse_decl() {
    bool is_const = false;
    Ty ty = parse_type(&is_const);
    if (ty == TY_VOID) error("змінна не може мати тип void");
    if (is_reference(ty)) error("локальне посилання не підтримується: посилання лише в параметрах");
    for (;;) {
        char name[MAX_TEXT];
        expect_ident(name);
        if (is("[")) {
            Ty aty = ty;
            while (is("[")) aty = array_ty(aty, parse_array_bound());
            if (is_array(array_elem(aty)) && is_array(array_elem(array_elem(aty))))
                error("більше двох вимірів масиву поки не підтримується");
            Local* al = add_local(name, aty, false);
            int slots = (size_of(aty) + 3) / 4;
            for (int i = 0; i < slots; ++i) {
                emit_local_address(al->index + i);
                emit_const(0);
                emit_i32_store();
            }
            if (accept("=")) {
                // T a[N] = { e0, e1, ... }: решта елементів лишається нулями.
                if (is_array(array_elem(aty)))
                    error("ініціалізатор двовимірного масиву поки не підтримується");
                if (is_struct(array_elem(aty)))
                    error("ініціалізатор масиву структур поки не підтримується");
                expect("{");
                int index = 0;
                if (!is("}")) {
                    for (;;) {
                        if (index >= array_count(aty))
                            error("забагато елементів ініціалізатора масиву");
                        Ty elem = array_elem(aty);
                        convert(parse_assign(), elem);
                        int temp = alloc_temp();
                        emit_local(OP_LOCAL_SET, temp);
                        emit_local_address(al->index);
                        if (size_of(elem) != 1) {
                            emit_const(index * size_of(elem));
                            emit(OP_I32_ADD);
                        } else if (index != 0) {
                            emit_const(index);
                            emit(OP_I32_ADD);
                        }
                        emit_local(OP_LOCAL_GET, temp);
                        emit_field_store(elem);
                        index++;
                        if (!accept(",")) break;
                    }
                }
                expect("}");
            }
            if (!accept(",")) break;
            continue;
        }
        if (is_struct(ty)) {
            if (is("=")) error("ініціалізатор структури поки не підтримується");
            Local* sl = add_local(name, ty, false);
            int slots = (size_of(ty) + 3) / 4;
            for (int i = 0; i < slots; ++i) {
                emit_local_address(sl->index + i);
                emit_const(0);
                emit_i32_store();
            }
            if (!accept(",")) break;
            continue;
        }
        int value_temp = alloc_temp();
        if (accept("=")) convert(parse_assign(), ty);
        else {
            if (is_const) error("const-змінна потребує початкового значення");
            emit_const(0);
        }
        emit_local(OP_LOCAL_SET, value_temp);
        Local* l = add_local(name, ty, is_const);  // ім'я видно після ініціалізатора
        emit_local_address(l->index);
        emit_local(OP_LOCAL_GET, value_temp);
        emit_i32_store();
        if (!accept(",")) break;
    }
    expect(";");
}

void parse_cond() {
    expect("(");
    to_bool(parse_assign());
    expect(")");
}

void parse_scoped_stmt() {
    open_scope();
    parse_stmt();
    close_scope();
}

void parse_while() {
    open_block(OP_BLOCK, BLOCK_EMPTY);
    int brk = depth - 1;
    open_block(OP_LOOP, BLOCK_EMPTY);
    int loop = depth - 1;
    parse_cond();
    emit(OP_I32_EQZ);
    emit_br(OP_BR_IF, brk);
    if (nloops == MAX_LOOPS || nbreaks == MAX_LOOPS) error("керування вкладено надто глибоко");
    brk_label[nbreaks++] = brk;
    cont_label[nloops++] = loop;
    parse_scoped_stmt();
    nloops--;
    nbreaks--;
    emit_br(OP_BR, loop);
    close_block();
    close_block();
}

// for (init; cond; step) body: крок розбирається раніше за тіло, а виконується
// після нього, тож його код відкладаємо в окремий буфер.
void parse_for() {
    expect("(");
    open_scope();
    if (at_type()) parse_decl();
    else if (!accept(";")) {
        parse_expr_stmt();
        expect(";");
    }
    open_block(OP_BLOCK, BLOCK_EMPTY);
    int brk = depth - 1;
    open_block(OP_LOOP, BLOCK_EMPTY);
    int loop = depth - 1;
    if (!is(";")) {
        to_bool(parse_assign());
        emit(OP_I32_EQZ);
        emit_br(OP_BR_IF, brk);
    }
    expect(";");
    int step_at = code->len;
    if (!is(")")) parse_expr_stmt();
    expect(")");
    Buf step;
    buf_init(step);
    for (int i = step_at; i < code->len; ++i) buf_byte(step, code->data[i]);
    code->len = step_at;
    open_block(OP_BLOCK, BLOCK_EMPTY);  // continue стрибає в кінець цього блоку
    if (nloops == MAX_LOOPS || nbreaks == MAX_LOOPS) error("керування вкладено надто глибоко");
    brk_label[nbreaks++] = brk;
    cont_label[nloops++] = depth - 1;
    parse_scoped_stmt();
    nloops--;
    nbreaks--;
    close_block();
    buf_bytes(*code, step);
    buf_free(step);
    emit_br(OP_BR, loop);
    close_block();
    close_block();
    close_scope();
}

void parse_stmt() {
    if (accept("{")) {
        open_scope();
        while (!accept("}")) {
            if (cur.kind == END) error("незакритий блок '{'");
            parse_stmt();
        }
        close_scope();
    } else if (at_type()) {
        parse_decl();
    } else if (accept("if")) {
        parse_cond();
        open_block(OP_IF, BLOCK_EMPTY);
        parse_scoped_stmt();
        if (accept("else")) {
            emit(OP_ELSE);
            parse_scoped_stmt();
        }
        close_block();
    } else if (accept("while")) {
        parse_while();
    } else if (accept("for")) {
        parse_for();
    } else if (is("switch")) {
        parse_switch();
    } else if (accept("return")) {
        if (!is(";")) {
            if (fn->ret == TY_VOID) error("void-функція не повертає значення");
            convert(parse_assign(), fn->ret);
        } else if (fn->ret != TY_VOID) {
            error("функція має повернути значення");
        }
        expect(";");
        emit_br(OP_BR, function_return_label);
    } else if (accept("break")) {
        if (nbreaks == 0) error("'break' поза циклом або switch");
        emit_br(OP_BR, brk_label[nbreaks - 1]);
        expect(";");
    } else if (accept("continue")) {
        if (nloops == 0) error("'continue' поза циклом");
        emit_br(OP_BR, cont_label[nloops - 1]);
        expect(";");
    } else if (accept("delete")) {
        bool array_delete = accept("[");
        if (array_delete) expect("]");
        Ty pointer = parse_assign();
        if (pointer == TY_NULLPTR) {
            emit(OP_DROP);
        } else {
            if (!is_pointer(pointer)) error("delete потребує типізований вказівник");
            int pointer_temp = alloc_temp();
            emit_local(OP_LOCAL_SET, pointer_temp);
            heap_pointer_local = pointer_temp;
            heap_allocation_kind = array_delete ? 2 : 1;
            emit_heap_deallocate();
        }
        expect(";");
    } else if (accept(";")) {
    } else {
        parse_expr_stmt();
        expect(";");
    }
}

// ------------------------------------------------------------ верхній рівень

// Оголошення функції: нове чи те саме, що вже було (прототип).
int declare_func(const char* name, Ty ret, int nparams, Ty* params, bool imported) {
    if (find_global(name) >= 0) error("ім'я функції вже використано змінною");
    int f = find_func(name);
    if (f >= 0) {
        Func* old = &funcs[f];
        bool match = old->ret == ret && old->nparams == nparams && old->imported == imported;
        for (int i = 0; match && i < nparams; ++i) match = old->params[i] == params[i];
        if (!match) error("оголошення функції не збігається з попереднім");
        return f;
    }
    if (imported && seen_own) error("extern \"C\" має йти до власних функцій");
    if (!imported) seen_own = true;
    if (nfuncs == MAX_FUNCS) error("забагато функцій");
    f = nfuncs++;
    Func* g = &funcs[f];
    copy_str(g->name, name, MAX_TEXT);
    g->ret = ret;
    g->nparams = nparams;
    for (int i = 0; i < nparams; ++i) g->params[i] = params[i];
    g->imported = imported;
    g->defined = false;
    g->type = type_index(nparams, ret != TY_VOID);
    g->code.data = nullptr;
    g->code.len = 0;
    g->code.cap = 0;
    return f;
}

// Сталий вираз ініціалізатора або межі масиву: обчислюється на етапі
// компіляції без генерації інструкцій для тіла функції. Ідентифікатори —
// лише enum або раніше оголошені const-скаляри.
int parse_global_const_primary() {
    if (accept("(")) {
        int value = parse_global_const_add();
        expect(")");
        return value;
    }
    if (cur.kind == NUMBER || cur.kind == CHAR) {
        int value = cur.value;
        advance();
        return value;
    }
    if (accept("true")) return 1;
    if (accept("false")) return 0;
    if (cur.kind == IDENT) {
        int e = find_enum_constant(cur.text);
        if (e >= 0) {
            int value = enum_constants[e].value;
            advance();
            return value;
        }
        int g = find_global(cur.text);
        if (g >= 0 && globals[g].is_const &&
            !is_pointer(globals[g].ty) && !is_array(globals[g].ty) &&
            !is_struct(globals[g].ty)) {
            int value = globals[g].initial;
            advance();
            return value;
        }
    }
    error("початкове значення глобальної змінної має бути сталим");
    return 0;
}

int parse_global_const_unary() {
    if (accept("+")) return parse_global_const_unary();
    if (accept("-")) {
        unsigned value = static_cast<unsigned>(parse_global_const_unary());
        return static_cast<int>(0u - value);
    }
    if (accept("!")) return parse_global_const_unary() == 0;
    if (accept("~")) return ~parse_global_const_unary();
    return parse_global_const_primary();
}

int parse_global_const_mul() {
    int value = parse_global_const_unary();
    while (accept("*")) {
        unsigned left = static_cast<unsigned>(value);
        unsigned right = static_cast<unsigned>(parse_global_const_unary());
        value = static_cast<int>(left * right);
    }
    return value;
}

int parse_global_const_add() {
    int value = parse_global_const_mul();
    while (is("+") || is("-")) {
        bool add = is("+");
        advance();
        unsigned left = static_cast<unsigned>(value);
        unsigned right = static_cast<unsigned>(parse_global_const_mul());
        value = static_cast<int>(add ? left + right : left - right);
    }
    return value;
}

void parse_global_decl(Ty ty, char* first_name, bool is_const) {
    if (ty == TY_VOID) error("глобальна змінна не може мати тип void");
    if (is_reference(ty)) error("глобальне посилання не підтримується");
    char name[MAX_TEXT];
    copy_str(name, first_name, MAX_TEXT);
    for (;;) {
        if (find_func(name) >= 0 || find_global(name) >= 0)
            error("глобальну змінну вже оголошено");
        if (nglobals == MAX_GLOBALS) error("забагато глобальних змінних");
        Ty gty = ty;
        bool unsized = false;
        while (is("[")) {
            advance();
            if (accept("]")) {
                unsized = true;  // межа з ініціалізатора: T a[] = { … }
                continue;
            }
            int bound = parse_global_const_add();
            expect("]");
            if (bound <= 0) error("межа масиву має бути додатною");
            gty = array_ty(gty, bound);
        }
        int initial = 0;
        bool has_initial = accept("=");
        if (is_const && !has_initial) error("const-змінна потребує початкового значення");
        int init_vals[MAX_GLOBAL_INIT];
        int init_count = 0;
        int init_string_id = -1;
        if (has_initial) {
            if (is_array(gty) || unsized) {
                // Глобальний масив: char s[] = "…" або T a[N] = { … }.
                if (cur.kind == STRING && ty == TY_CHAR) {
                    init_string_id = add_string(cur.sval, cur.slen);
                    init_count = cur.slen + 1;
                    advance();
                } else if (accept("{")) {
                    while (!accept("}")) {
                        if (init_count == MAX_GLOBAL_INIT)
                            error("забагато елементів ініціалізатора масиву");
                        if (is_pointer(ty)) {
                            if (accept("nullptr")) init_vals[init_count] = 0;
                            else if (cur.kind == STRING) {
                                int id = add_string(cur.sval, cur.slen);
                                init_vals[init_count] = STR_BASE + str_off[id];
                                advance();
                            } else {
                                error("елемент ініціалізатора вказівника має бути nullptr або рядком");
                            }
                        } else {
                            init_vals[init_count] = parse_global_const_add();
                        }
                        ++init_count;
                        if (!accept(",")) { expect("}"); break; }
                    }
                } else {
                    error("ініціалізатор масиву має бути у фігурних дужках");
                }
                if (unsized) {
                    if (init_count == 0) error("порожній масив без межі");
                    gty = array_ty(ty, init_count);
                } else if (init_count > array_count(gty)) {
                    error("забагато елементів ініціалізатора масиву");
                }
            } else {
                if (is_struct(gty)) error("ініціалізатор структури поки не підтримується");
                if (is_pointer(gty)) {
                    if (accept("nullptr")) initial = 0;
                    else if (cur.kind == STRING) {
                        int id = add_string(cur.sval, cur.slen);
                        initial = STR_BASE + str_off[id];
                        advance();
                    } else error("початкове значення вказівника має бути nullptr або рядковий літерал");
                } else {
                    initial = parse_global_const_add();
                }
            }
        }
        if (gty == TY_BOOL) initial = initial != 0;
        if (gty == TY_CHAR) {
            initial &= 255;
            if (initial & 128) initial -= 256;
        }
        int gsize = (size_of(gty) + 3) / 4 * 4;
        if (gsize < 4) gsize = 4;
        global_bytes = (global_bytes + 3) / 4 * 4;
        if (global_bytes + gsize > GLOBAL_DATA_MAX) error("забагато глобальних даних");
        Global* g = &globals[nglobals];
        copy_str(g->name, name, MAX_TEXT);
        g->ty = gty;
        g->address = 4 + global_bytes;
        g->initial = initial;
        g->is_const = is_const;
        if (!is_struct(gty) && !is_array(gty)) {
            unsigned v = static_cast<unsigned>(initial);
            int at = global_bytes;
            gdata[at] = static_cast<char>(v & 0xffu);
            gdata[at + 1] = static_cast<char>((v >> 8) & 0xffu);
            gdata[at + 2] = static_cast<char>((v >> 16) & 0xffu);
            gdata[at + 3] = static_cast<char>((v >> 24) & 0xffu);
        }
        if (is_array(gty)) {
            // Байти ініціалізованих елементів; решта масиву вже нульова.
            Ty elem = array_elem(gty);
            int esize = size_of(elem);
            if (init_string_id >= 0) {
                int at = global_bytes;
                for (int i = 0; i < str_size[init_string_id]; ++i)
                    gdata[at + i] = str_pool[str_off[init_string_id] + i];
                gdata[at + str_size[init_string_id]] = 0;
            } else {
                for (int i = 0; i < init_count; ++i) {
                    unsigned v = static_cast<unsigned>(init_vals[i]);
                    int at = global_bytes + i * esize;
                    gdata[at] = static_cast<char>(v & 0xffu);
                    if (esize > 1) {
                        gdata[at + 1] = static_cast<char>((v >> 8) & 0xffu);
                        gdata[at + 2] = static_cast<char>((v >> 16) & 0xffu);
                        gdata[at + 3] = static_cast<char>((v >> 24) & 0xffu);
                    }
                }
            }
        }
        global_bytes += gsize;
        ++nglobals;
        if (!accept(",")) break;
        expect_ident(name);
    }
    expect(";");
}


// struct Name { int a; char b; ... }; — поля int/unsigned/bool/char і
// типізовані вказівники (масиви в полях - окремий крок). Розкладка та сама,
// що в Stage 0 (src/types.hpp): поле починається з кратності свого
// вирівнювання, розмір структури - кратний найбільшому вирівнюванню полів.
void parse_struct() {
    expect("struct");
    char sname[MAX_TEXT];
    expect_ident(sname);
    int existing = find_struct(sname);
    if (existing >= 0 && structs[existing].complete)
        error("ім'я структури вже використано");
    if (existing < 0 && (find_enum_type(sname) >= 0 || find_func(sname) >= 0 ||
                         find_global(sname) >= 0))
        error("ім'я структури вже використано");
    // struct Node; — неповний тип: на нього вже можна вказувати, а тіло
    // буде пізніше (struct Node { … };).
    if (accept(";")) {
        if (existing >= 0) return;  // уже оголошений неповним
        if (nstructs == MAX_STRUCTS) error("забагато структур");
        StructType* fwd = &structs[nstructs++];
        copy_str(fwd->name, sname, MAX_TEXT);
        fwd->nfields = 0;
        fwd->size = 0;
        fwd->align = 1;
        fwd->complete = false;
        return;
    }
    int si;
    if (existing >= 0) {
        si = existing;
    } else {
        if (nstructs == MAX_STRUCTS) error("забагато структур");
        si = nstructs++;
        copy_str(structs[si].name, sname, MAX_TEXT);
    }
    StructType* s = &structs[si];
    s->nfields = 0;
    s->size = 0;
    s->align = 1;
    s->complete = true;
    expect("{");
    int offset = 0;
    int align = 1;
    while (!accept("}")) {
        if (cur.kind == END) error("незакритий struct");
        Ty base_ty = parse_type(nullptr);
        if (base_ty == TY_VOID) error("поле не може мати тип void");
        for (;;) {
            char fname[MAX_TEXT];
            expect_ident(fname);
            Ty fty = base_ty;
            while (is("[")) fty = array_ty(fty, parse_array_bound());
            if (field_index(si, fname) >= 0) error("поле вже оголошено");
            if (s->nfields == MAX_FIELDS) error("забагато полів структури");
            int a = align_of(fty);
            if (a > align) align = a;
            offset = (offset + a - 1) / a * a;
            Field* f = &s->fields[s->nfields++];
            copy_str(f->name, fname, MAX_TEXT);
            f->ty = fty;
            f->offset = offset;
            offset += size_of(fty);
            if (!accept(",")) break;
        }
        expect(";");
    }
    expect(";");
    s->align = align;
    if (offset == 0) offset = 1;
    s->size = (offset + align - 1) / align * align;
}

// Значення enum і мітка case: той самий обчислювач сталих виразів, що й для
// меж масивів, — з enum-сталими, const-скалярами, дужками й + - *.
int parse_enum_value() {
    return parse_global_const_add();
}

// Stage 1 приймає звичайні іменовані enum як i32 та зберігає імена значень.
// Це мінімальна форма, потрібна для тегів токенів і кодів інструкцій kcc.
void parse_enum() {
    expect("enum");
    char type_name[MAX_TEXT];
    type_name[0] = '\0';
    // enum { … }; — безіменне перелічення: лише сталі, без імені типу.
    if (!is("{")) {
        expect_ident(type_name);
        if (find_enum_type(type_name) >= 0 || find_enum_constant(type_name) >= 0 ||
            find_func(type_name) >= 0 || find_global(type_name) >= 0)
            error("ім'я enum уже використано");
        if (nenum_types == MAX_ENUM_TYPES) error("забагато типів enum");
        copy_str(enum_types[nenum_types++].name, type_name, MAX_TEXT);
    }
    expect("{");
    int next_value = 0;
    for (;;) {
        char name[MAX_TEXT];
        expect_ident(name);
        if (find_enum_constant(name) >= 0 || find_enum_type(name) >= 0)
            error("значення enum уже оголошено");
        if (find_func(name) >= 0 || find_global(name) >= 0)
            error("ім'я значення enum уже використано");
        if (accept("=")) next_value = parse_enum_value();
        if (nenum_constants == MAX_ENUM_CONSTANTS) error("забагато значень enum");
        copy_str(enum_constants[nenum_constants].name, name, MAX_TEXT);
        enum_constants[nenum_constants].value = next_value++;
        nenum_constants++;
        if (accept("}")) break;
        expect(",");
        if (accept("}")) break;  // дозволити кому після останнього значення
    }
    expect(";");
}

void parse_switch_body() {
    while (!is("case") && !is("default") && !is("}")) {
        if (cur.kind == END) error("незакритий switch");
        parse_stmt();
    }
}

// Обмежений switch для компілятора: послідовність груп case/default,
// без неявного провалювання між різними групами. Сусідні case групуються.
void parse_switch() {
    expect("switch");
    expect("(");
    Ty switch_type = parse_assign();
    if (switch_type == TY_VOID || is_pointer(switch_type) || switch_type == TY_NULLPTR)
        error("switch потребує цілого значення");
    convert(switch_type, TY_INT);
    int value_temp = alloc_temp();
    emit_local(OP_LOCAL_SET, value_temp);
    expect(")");
    expect("{");

    open_block(OP_BLOCK, BLOCK_EMPTY);
    int switch_label = depth - 1;
    if (nbreaks == MAX_LOOPS) error("керування вкладено надто глибоко");
    brk_label[nbreaks++] = switch_label;

    int opened_ifs = 0;
    int seen_values[MAX_SWITCH_CASES];
    int nseen = 0;
    bool first_group = true;
    bool saw_default = false;

    while (!accept("}")) {
        if (accept("case")) {
            if (saw_default) error("case не може йти після default");
            int group_values[MAX_SWITCH_CASES];
            int group_count = 0;
            for (;;) {
                if (group_count == MAX_SWITCH_CASES) error("забагато міток case");
                int v = parse_enum_value();
                for (int i = 0; i < nseen; ++i)
                    if (seen_values[i] == v) error("значення case повторюється");
                if (nseen == MAX_SWITCH_CASES) error("забагато міток case");
                seen_values[nseen++] = v;
                group_values[group_count++] = v;
                expect(":");
                if (!accept("case")) break;
            }

            if (!first_group) emit(OP_ELSE);
            emit_local(OP_LOCAL_GET, value_temp);
            emit_const(group_values[0]);
            emit(OP_I32_EQ);
            for (int i = 1; i < group_count; ++i) {
                emit_local(OP_LOCAL_GET, value_temp);
                emit_const(group_values[i]);
                emit(OP_I32_EQ);
                emit(OP_I32_OR);
            }
            open_block(OP_IF, BLOCK_EMPTY);
            opened_ifs++;
            parse_switch_body();
            first_group = false;
        } else if (accept("default")) {
            if (saw_default) error("default повторюється");
            expect(":");
            saw_default = true;
            if (!first_group) emit(OP_ELSE);
            parse_switch_body();
            if (!is("}")) error("default має бути останньою міткою switch");
            if (first_group) first_group = false;
        } else {
            error("очікувалась мітка case або default");
        }
    }

    while (opened_ifs > 0) {
        close_block();
        opened_ifs--;
    }
    close_block();
    nbreaks--;
}

void parse_function() {
    bool imported = false;
    if (accept("extern")) {
        if (cur.kind != STRING || cur.slen != 1 || cur.sval[0] != 'C')
            error("підтримується лише extern \"C\"");
        advance();
        imported = true;
    }
    bool ret_const = false;
    Ty ret = parse_type(&ret_const);
    if (is_reference(ret)) error("функція не повертає посилання");
    char name[MAX_TEXT];
    expect_ident(name);
    if (!is("(")) {
        if (imported) error("extern \"C\" підтримується лише для функцій");
        parse_global_decl(ret, name, ret_const);
        return;
    }
    if (is_struct(ret)) error("структура за значенням у результаті поки не підтримується");
    expect("(");
    Ty params[MAX_PARAMS];
    bool param_const[MAX_PARAMS];
    char pnames[MAX_PARAMS][MAX_TEXT];
    int n = 0;
    if (is("void") && nxt.kind == PUNCT && same(nxt.text, ")")) advance();
    if (!is(")")) {
        for (;;) {
            if (n == MAX_PARAMS) error("забагато параметрів");
            param_const[n] = false;
            params[n] = parse_type(&param_const[n]);
            if (params[n] == TY_VOID) error("параметр не може мати тип void");
            if (is_struct(params[n])) error("структура за значенням у параметрі поки не підтримується");
            pnames[n][0] = '\0';
            if (cur.kind == IDENT) expect_ident(pnames[n]);
            ++n;
            if (!accept(",")) break;
        }
    }
    expect(")");
    int f = declare_func(name, ret, n, params, imported);
    if (accept(";")) return;
    if (imported) error("extern \"C\" — лише оголошення без тіла");
    if (funcs[f].defined) error("функцію вже визначено");
    funcs[f].defined = true;

    fn = &funcs[f];
    Buf body;
    buf_init(body);
    code = &body;
    nlocals = 0;
    next_index = 0;
    scope_depth = 0;
    depth = 1;
    nloops = 0;
    nbreaks = 0;
    open_scope();
    for (int i = 0; i < n; ++i) add_local(pnames[i][0] ? pnames[i] : "", params[i], param_const[i]);

    // Параметри й локальні скаляри зберігаються у кадрі лінійної пам'яті.
    wasm_temp_base = n;
    wasm_temp_count = 0;
    frame_base_local = alloc_temp();
    open_block(OP_BLOCK, ret == TY_VOID ? BLOCK_EMPTY : BLOCK_I32);
    function_return_label = depth - 1;

    expect("{");
    while (!accept("}")) {
        if (cur.kind == END) error("незакрите тіло функції");
        parse_stmt();
    }
    close_scope();
    if (ret != TY_VOID) emit_const(0);
    close_block();
    emit_local(OP_LOCAL_GET, frame_base_local);
    emit_wasm_global_set(STACK_POINTER_GLOBAL);
    emit(OP_RETURN);
    emit(OP_END);

    int frame_bytes = next_index * 4;
    Buf entry;
    buf_init(entry);
    code = &entry;
    if (wasm_temp_count > 0) {
        buf_uleb(entry, 1u);
        buf_uleb(entry, static_cast<unsigned>(wasm_temp_count));
        buf_byte(entry, 0x7f);
    } else {
        buf_uleb(entry, 0u);
    }
    emit_wasm_global_get(STACK_POINTER_GLOBAL);
    emit_local(OP_LOCAL_SET, frame_base_local);
    // Не дозволяти кадрам зростати вниз у зарезервовані адреси глобальних даних.
    emit_wasm_global_get(STACK_POINTER_GLOBAL);
    emit_const(frame_bytes);
    emit(OP_I32_SUB);
    emit_const(STACK_MIN_ADDRESS);
    emit(OP_I32_LT_S);
    emit(OP_IF);
    emit(BLOCK_EMPTY);
    emit(OP_UNREACHABLE);
    emit(OP_END);
    emit_wasm_global_get(STACK_POINTER_GLOBAL);
    emit_const(frame_bytes);
    emit(OP_I32_SUB);
    emit_wasm_global_set(STACK_POINTER_GLOBAL);
    for (int i = 0; i < n; ++i) {
        emit_local_address(i);
        emit_local(OP_LOCAL_GET, i);
        emit_i32_store();
    }
    buf_bytes(entry, body);
    buf_free(body);
    fn->code = entry;
    code = nullptr;
}

// ------------------------------------------------------------ модуль

void write_module() {
    int main_f = find_func("main");
    if (main_f < 0 || !funcs[main_f].defined) error("немає визначення функції main");
    if (funcs[main_f].ret != TY_INT || funcs[main_f].nparams != 0) error("main має бути 'int main()'");
    for (int i = 0; i < nfuncs; ++i)
        if (!funcs[i].imported && !funcs[i].defined) error("функцію оголошено, але не визначено");

    Buf out;
    buf_init(out);
    // магія \0asm і версія 1
    buf_byte(out, 0x00);
    buf_byte(out, 0x61);
    buf_byte(out, 0x73);
    buf_byte(out, 0x6d);
    buf_byte(out, 0x01);
    buf_byte(out, 0x00);
    buf_byte(out, 0x00);
    buf_byte(out, 0x00);

    Buf sec;
    buf_init(sec);
    // 1: типи
    buf_uleb(sec, static_cast<unsigned>(ntypes));
    for (int i = 0; i < ntypes; ++i) {
        buf_byte(sec, 0x60);
        buf_uleb(sec, static_cast<unsigned>(types[i].nparams));
        for (int k = 0; k < types[i].nparams; ++k) buf_byte(sec, 0x7f);
        buf_uleb(sec, types[i].result ? 1u : 0u);
        if (types[i].result) buf_byte(sec, 0x7f);
    }
    buf_section(out, 1, sec);

    // 2: імпорти (env.ім'я)
    int nimports = 0;
    for (int i = 0; i < nfuncs; ++i)
        if (funcs[i].imported) ++nimports;
    if (nimports > 0) {
        sec.len = 0;
        buf_uleb(sec, static_cast<unsigned>(nimports));
        for (int i = 0; i < nfuncs; ++i) {
            if (!funcs[i].imported) continue;
            buf_name(sec, "env");
            buf_name(sec, funcs[i].name);
            buf_byte(sec, 0x00);
            buf_uleb(sec, static_cast<unsigned>(funcs[i].type));
        }
        buf_section(out, 2, sec);
    }

    // 3: функції (номер типу кожної визначеної)
    sec.len = 0;
    buf_uleb(sec, static_cast<unsigned>(nfuncs - nimports));
    for (int i = nimports; i < nfuncs; ++i) buf_uleb(sec, static_cast<unsigned>(funcs[i].type));
    buf_section(out, 3, sec);

    // 5: пам'ять — 64 сторінки (4 МіБ): дані й рядки знизу, стек згори, купа між.
    sec.len = 0;
    buf_uleb(sec, 1u);
    buf_byte(sec, 0x00);
    buf_uleb(sec, MEMORY_PAGES);
    buf_section(out, 5, sec);

    // 6: верхівка стека (росте вниз від STACK_TOP) і початок купи new (росте
    // вгору від даних і рядків).
    sec.len = 0;
    buf_uleb(sec, 3u);
    // Верхівка стека.
    buf_byte(sec, 0x7f);
    buf_byte(sec, 0x01);
    buf_byte(sec, 0x41);
    buf_sleb(sec, STACK_TOP);
    buf_byte(sec, 0x0b);
    // Вершина купи.
    buf_byte(sec, 0x7f);
    buf_byte(sec, 0x01);
    buf_byte(sec, 0x41);
    buf_sleb(sec, HEAP_START);
    buf_byte(sec, 0x0b);
    // Початок списку вільних блоків.
    buf_byte(sec, 0x7f);
    buf_byte(sec, 0x01);
    buf_byte(sec, 0x41);
    buf_sleb(sec, 0);
    buf_byte(sec, 0x0b);
    buf_section(out, 6, sec);

    // 7: експорт main і memory
    sec.len = 0;
    buf_uleb(sec, 2u);
    buf_name(sec, "main");
    buf_byte(sec, 0x00);
    buf_uleb(sec, static_cast<unsigned>(main_f));
    buf_name(sec, "memory");
    buf_byte(sec, 0x02);
    buf_uleb(sec, 0u);
    buf_section(out, 7, sec);

    // 10: код
    sec.len = 0;
    buf_uleb(sec, static_cast<unsigned>(nfuncs - nimports));
    for (int i = nimports; i < nfuncs; ++i) {
        buf_uleb(sec, static_cast<unsigned>(funcs[i].code.len));
        buf_bytes(sec, funcs[i].code);
    }
    buf_section(out, 10, sec);

    // 11: дані в лінійній пам'яті: глобальні від адреси 4, рядкові літерали
    // від STR_BASE. Порожній сегмент не пишемо.
    if (nglobals > 0 || str_pool_len > 0) {
        sec.len = 0;
        int segments = 0;
        if (nglobals > 0) ++segments;
        if (str_pool_len > 0) ++segments;
        buf_uleb(sec, static_cast<unsigned>(segments));
        if (nglobals > 0) {
            buf_byte(sec, 0x00);  // активний сегмент пам'яті 0
            buf_byte(sec, 0x41);  // i32.const
            buf_sleb(sec, 4);
            buf_byte(sec, 0x0b);  // end
            buf_uleb(sec, static_cast<unsigned>(global_bytes));
            for (int i = 0; i < global_bytes; ++i) buf_byte(sec, gdata[i] & 0xff);
        }
        if (str_pool_len > 0) {
            buf_byte(sec, 0x00);
            buf_byte(sec, 0x41);
            buf_sleb(sec, STR_BASE);
            buf_byte(sec, 0x0b);
            buf_uleb(sec, static_cast<unsigned>(str_pool_len));
            for (int i = 0; i < str_pool_len; ++i) buf_byte(sec, str_pool[i] & 0xff);
        }
        buf_section(out, 11, sec);
    }

    for (int i = 0; i < out.len; ++i) putchar(out.data[i] & 0xff);
    buf_free(sec);
    buf_free(out);
}

int main() {
    // Буфер вихідних глобальних даних живе в купі, щоб не займав увесь
    // статичний ліміт разом із таблицями самого компілятора.
    gdata = new char[GLOBAL_DATA_MAX];
    for (int i = 0; i < GLOBAL_DATA_MAX; ++i) gdata[i] = 0;

    // Stage 0 додає цей прихований імпорт у кожен модуль, навіть без виклику.
    Ty runtime_error_params[1] = { TY_INT };
    declare_func("kcc_runtime_error", TY_VOID, 1, runtime_error_params, true);

    lx.ch = ' ';
    lx.ahead = getchar();
    lx.line = 1;
    lex(nxt);
    lex(after_nxt);
    advance();
    while (cur.kind != END) {
        if (is("enum")) parse_enum();
        else if (is("struct")) parse_struct();
        else parse_function();
    }
    write_module();
    for (int i = 0; i < nfuncs; ++i)
        if (funcs[i].code.data) buf_free(funcs[i].code);
    return 0;
}
