// Привіт від kcc: вивід посимвольно через putchar, який дає сторінка.
extern "C" int putchar(int c);

void say(int a, int b, int c, int d, int e) {
    putchar(a); putchar(b); putchar(c); putchar(d); putchar(e);
}

int main() {
    say('H', 'e', 'l', 'l', 'o');
    say(',', ' ', 'k', 'c', 'c');
    putchar('!');
    putchar('\n');
    return 0;
}
