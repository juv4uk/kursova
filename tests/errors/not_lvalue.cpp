// expect-error: потребує змінної або *вказівника (lvalue)
int main() { int a = 1; (a + 1) = 5; return a; }
