// Посилання на структуру: T& і const T& у параметрах.
struct Pair { int a; int b; };

void bump(Pair& p) {
    p.a = p.a + 1;
    p.b = p.b + 10;
}

int sum(const Pair& p) {
    return p.a + p.b;
}

int main() {
    Pair q;
    q.a = 1;
    q.b = 2;
    bump(q);
    if (q.a != 2) return 1;
    if (q.b != 12) return 2;
    if (sum(q) != 14) return 3;
    return 0;
}
