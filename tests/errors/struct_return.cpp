// expect-error: функція не може повертати структуру
struct Point { int x, y; };
Point make() { Point p = {1, 2}; return p; }
int main() { return 0; }
