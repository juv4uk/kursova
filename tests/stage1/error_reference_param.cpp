// stage1-error: несумісний тип посилання
struct Buf { int len; };
void grow(Buf& b) { b.len = 1; }
int main() {
    int x = 1;
    grow(x);
    return 0;
}
