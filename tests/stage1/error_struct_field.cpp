// stage1-error: немає такого поля структури
struct P { int x; };
int main() {
    P p;
    p.x = 1;
    return p.y;
}
