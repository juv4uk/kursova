// expect-error: не можна змінювати 'const int'
const int t[2] = {1, 2};
int main() { t[0] = 5; return t[0]; }
