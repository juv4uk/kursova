// ++ і -- для типізованих вказівників: постфіксні, префіксні, локальні й глобальні.
int* saved = nullptr;

int main() {
    int a = 1;
    int* p = &a;

    int* old = p++;
    if (old != &a) return 1;
    if (p - &a != 1) return 2;
    if (p-- != &a + 1) return 3;
    if (p != &a) return 4;
    if (++p != &a + 1) return 5;
    if (--p != &a) return 6;
    if (*p != 1) return 7;

    char c = 'A';
    char* q = &c;
    if (*q++ != 'A') return 8;
    if (q - &c != 1) return 9;
    if (*--q != 'A') return 10;

    const char* r = &c;
    r++;
    if (r - &c != 1) return 11;
    if (*r != 'A') return 12;

    saved = &a;
    saved++;
    if (saved - &a != 1) return 13;
    saved--;
    if (saved != &a) return 14;
    if (++saved - &a != 1) return 15;

    return 0;
}
