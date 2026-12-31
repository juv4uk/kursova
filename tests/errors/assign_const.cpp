// expect-error: не можна змінювати 'const int'
int main() { const int c = 1; c = 2; return c; }
