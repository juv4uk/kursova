// Вкладена структура полем: розкладка, доступ через ланцюжок крапок, копія.
struct Inner { int a; char c; };
struct Outer { int head; Inner in; int tail; };

int main() {
    Outer o;
    o.head = 1;
    o.in.a = 5;
    o.in.c = 'x';
    o.tail = 9;
    if (o.head != 1) return 1;
    if (o.in.a != 5) return 2;
    if (o.in.c != 'x') return 3;
    if (o.tail != 9) return 4;
    Outer p;
    p = o;
    if (p.in.a != 5) return 5;
    if (p.tail != 9) return 6;
    return 0;
}
