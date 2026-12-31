// expect-error: не можна перетворити 'const int (*)[3]' на 'int (*)[3]'
const int m[2][3] = {{1, 2, 3}, {4, 5, 6}};
int first(int r[][3]) { return r[0][0]; }
int main() { return first(m); }
