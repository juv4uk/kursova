// expect-error: глобальний масив приймає лише сталі значення
int x = 1;
int g[2] = {x, 2};
int main() { return g[1]; }
