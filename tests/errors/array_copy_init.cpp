// expect-error: масив ініціалізується списком {...}
int main() { int a[3] = {1, 2, 3}; int b[3] = a; return b[0]; }
