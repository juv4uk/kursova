// & на полі й елементі масиву: адреса поля через вказівник.
struct Item { int v; };
struct Box { int count; Item items[4]; };

int main() {
    Box b;
    b.count = 2;
    b.items[0].v = 5;
    b.items[1].v = 7;
    Item* p = &b.items[1];
    if (p->v != 7) return 1;
    p->v = 9;
    if (b.items[1].v != 9) return 2;
    int a[3];
    a[0] = 4;
    a[1] = 6;
    int* q = &a[1];
    if (*q != 6) return 3;
    *q = 8;
    if (a[1] != 8) return 4;
    return 0;
}
