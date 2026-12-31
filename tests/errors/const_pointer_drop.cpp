// expect-error: не можна перетворити 'const int*' на 'int*'
int main() { const int c = 1; int* p = &c; return *p; }
