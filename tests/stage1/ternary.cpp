// c ? a : b: умова, обидві гілки, спільний тип, nullptr і вкладені ?:.
int choose(int c, int a, int b) { return c ? a : b; }

int main() {
    if (choose(1, 7, 9) != 7) return 1;
    if (choose(0, 7, 9) != 9) return 2;

    int x = 5;
    int y = x > 3 ? 10 : 20;
    if (y != 10) return 3;
    if ((x < 3 ? 10 : 20) != 20) return 4;

    bool flag = true;
    if ((flag ? 1 : 2) != 1) return 5;

    char c = 'a';
    char d = c == 'a' ? 'A' : 'B';
    if (d != 65) return 6;

    unsigned u = 1;
    unsigned v = u ? 7u : 8u;
    if (v != 7) return 7;

    int* p = &x;
    int* q = nullptr;
    int* r = flag ? p : q;
    if (r != p) return 8;
    int* s = flag ? q : p;
    if (s != nullptr) return 9;
    int* t = flag ? nullptr : p;
    if (t != nullptr) return 10;

    if ((x == 5 ? (y == 10 ? 1 : 2) : 3) != 1) return 11;

    // гілка з побічною дією виконується лише тоді, коли її обрано
    int side = 0;
    int pick = flag ? (side = 4) : (side = 8);
    if (pick != 4 || side != 4) return 12;
    pick = !flag ? (side = 8) : (side = 5);
    if (pick != 5 || side != 5) return 13;

    return 0;
}
