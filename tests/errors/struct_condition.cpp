// expect-error: структура 'Point' не годиться в умові if
struct Point { int x, y; };
int main() { Point p = {1, 2}; if (p) return 1; return 0; }
