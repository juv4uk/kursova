// expect-error: не можна змінювати 'const char'
int main() { const char* p = "abc"; p[0] = 'x'; return 0; }
