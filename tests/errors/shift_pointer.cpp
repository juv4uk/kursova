// expect-error: оператор '<<' не застосовний до 'int*' і 'int'
int main() { int x = 1; int* p = &x; int* q = p << 1; return 0; }
