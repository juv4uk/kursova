// expect-error: масив не можна присвоїти чи змінити цілим
int main() { int a[3] = {1, 2, 3}; int b[3]; b = a; return b[0]; }
