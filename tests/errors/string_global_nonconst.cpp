// expect-error: глобальна змінна приймає лише сталий вираз
int x = 5;
int* p = &x + 1;
int main() { return 0; }
