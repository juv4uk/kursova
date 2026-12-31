// Побітові операції й unsigned: & | ^ ~ << >>, складені &= |= ^= <<= >>=,
// шістнадцяткові літерали, суфікс u, беззнакові ділення, остача й порівняння,
// >> логічний для unsigned і арифметичний для int, LEB128 як у секціях .wasm.
extern "C" void print_i32(int v);
extern "C" int putchar(int c);

void out(int v) {
    print_i32(v);
    putchar('\n');
}
void out_u(unsigned v) {
    if (v >= 10u) out_u(v / 10u);
    putchar('0' + static_cast<int>(v % 10u));
}
void line_u(unsigned v) {
    out_u(v);
    putchar('\n');
}
const char hex_digits[] = "0123456789abcdef";
void hex_byte(unsigned b) {
    putchar(hex_digits[(b >> 4) & 0xf]);
    putchar(hex_digits[b & 0xf]);
}

// Беззнаковий LEB128: по 7 біт, старший біт байта каже «далі ще байт».
int uleb(unsigned v, char* out) {
    int n = 0;
    for (;;) {
        unsigned byte = v & 0x7fu;
        v >>= 7;
        if (v != 0) byte |= 0x80u;
        out[n++] = static_cast<char>(byte);
        if (v == 0) return n;
    }
}
// Знаковий LEB128: зупиняємось, коли решта — лише знак.
int sleb(int v, char* out) {
    int n = 0;
    for (;;) {
        int byte = v & 0x7f;
        v >>= 7;  // арифметичний зсув: знак зберігається
        bool done = (v == 0 && (byte & 0x40) == 0) || (v == -1 && (byte & 0x40) != 0);
        if (!done) byte |= 0x80;
        out[n++] = static_cast<char>(byte);
        if (done) return n;
    }
}
void dump(const char* bytes, int n) {
    for (int i = 0; i < n; ++i) {
        hex_byte(static_cast<unsigned>(bytes[i]) & 0xffu);
        putchar(i + 1 < n ? ' ' : '\n');
    }
}

const unsigned MASK = 0xFFFF0000;
const int FLAGS = 1 << 3 | 1 << 5;

int main() {
    out(0x7f + 0X10);
    out(12 & 10);
    out(12 | 3);
    out(12 ^ 10);
    out(~0);
    out(~5);
    out(1 << 10);
    out(-16 >> 2);
    line_u(0xFFFFFFF0u >> 2);
    line_u(MASK);
    out(FLAGS);
    line_u(4294967295u / 3u);
    line_u(4294967295u % 1000u);
    out(-1 < 1u);  // -1 стає 4294967295u, як у C++
    out(static_cast<int>(3000000000u));
    unsigned u = 1;
    u <<= 31;
    line_u(u);
    u >>= 30;
    line_u(u);
    int x = 0xF0;
    x &= 0x3C;
    x |= 1;
    x ^= 0xFF;
    out(x);
    unsigned big = 0;
    big -= 1;  // перехід через нуль визначений для unsigned
    line_u(big);
    char buf[8];
    dump(buf, uleb(624485u, buf));
    dump(buf, uleb(127u, buf));
    dump(buf, uleb(0xFFFFFFFFu, buf));
    dump(buf, sleb(-123456, buf));
    dump(buf, sleb(63, buf));
    dump(buf, sleb(64, buf));
    dump(buf, sleb(-1, buf));
    int bits = 0;
    for (unsigned v = 0xB6u; v; v &= v - 1) ++bits;
    out(bits);
    out((5 & 3) == 1);
    out(sizeof(unsigned) + sizeof(unsigned int));
    return 0;
}
