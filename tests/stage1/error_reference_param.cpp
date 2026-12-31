// stage1-error: посилання в параметрі поки не підтримується
struct Buf { int len; };
void grow(Buf& b) { b.len = 1; }
int main() {
    Buf b;
    grow(b);
    return 0;
}
