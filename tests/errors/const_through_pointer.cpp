// expect-error: не можна змінювати 'const int'
void f(const int* p) { *p = 5; }
int main() { int a = 1; f(&a); return a; }
