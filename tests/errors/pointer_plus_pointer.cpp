// expect-error: оператор '+' не застосовний до 'int*' і 'int*'
int main() { int a = 1; int* p = &a; int* q = p + p; return 0; }
