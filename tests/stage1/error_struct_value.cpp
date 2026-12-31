// stage1-error: структура за значенням у параметрі поки не підтримується
struct P { int x; };
int get(P p) { return p.x; }
int main() { return 0; }
