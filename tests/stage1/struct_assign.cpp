// Присвоєння структури цілком: побайтова копія, незалежна від джерела.
struct Point { int x; int y; char tag; };

Point origin;

int main() {
    Point a;
    a.x = 3;
    a.y = 4;
    a.tag = 'A';
    Point b;
    b = a;
    if (b.x != 3) return 1;
    if (b.y != 4) return 2;
    if (b.tag != 'A') return 3;
    a.x = 9;
    if (b.x != 3) return 4;
    origin = b;
    if (origin.x != 3 || origin.y != 4) return 5;
    Point c;
    c = origin;
    if (c.tag != 'A') return 6;
    return 0;
}
