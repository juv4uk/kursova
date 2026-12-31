// stage1-error: не можна змінювати поле const-структури
struct Pair { int a; };

void change(const Pair& p) {
    p.a = 5;
}

int main() {
    Pair q;
    q.a = 1;
    change(q);
    return 0;
}
