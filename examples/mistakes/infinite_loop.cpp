// Нескінченний цикл: сторінка не зависає, а зупиняє програму.
extern "C" int putchar(int c);

int main() {
    int i = 0;
    while (i >= 0) {
        i = i * 1;  // забули i++
    }
    putchar('!');
    return 0;
}
