// expect-error: структуру 'Point' вже визначено
struct Point { int x, y; };
struct Point { int a; };
int main() { return 0; }
