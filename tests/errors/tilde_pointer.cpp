// expect-error: унарний '~' не застосовний до 'int*'
int main() { int x = 1; int* p = &x; return ~p == nullptr; }
