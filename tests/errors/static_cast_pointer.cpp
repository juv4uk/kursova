// expect-error: static_cast з 'int*' на 'int' не підтримується
int main() { int x = 1; int* p = &x; return static_cast<int>(p); }
