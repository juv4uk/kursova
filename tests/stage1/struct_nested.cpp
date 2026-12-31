// Вкладена структура полем: o.in.v, o.in.v = ..., ++, -> і поля поруч.
struct Inner {
    int v;
    char c;
};

struct Outer {
    Inner in;
    int n;
    Inner second;
};

int main() {
    Outer o;
    o.in.v = 7;
    o.in.c = 'A';
    o.n = 3;
    o.second.v = 9;
    if (o.in.v != 7) return 1;
    if (o.in.c != 65) return 2;
    if (o.n != 3) return 3;
    if (o.second.v != 9) return 4;

    Outer* p = &o;
    p->in.v = 11;
    if (o.in.v != 11) return 5;
    if (p->second.v != 9) return 6;
    p->n += 4;
    if (o.n != 7) return 7;

    o.in.v += 5;
    if (o.in.v != 16) return 8;
    o.in.v++;
    if (o.in.v != 17) return 9;
    if (o.in.c != 65) return 10;

    if (o.in.v != 17) return 11;

    return 0;
}
