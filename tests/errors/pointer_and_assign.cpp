// expect-error: для вказівника є лише += і -= з цілим, а не '&='
int main() { int x = 1; int* p = &x; p &= 1; return 0; }
