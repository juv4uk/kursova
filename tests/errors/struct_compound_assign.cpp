// expect-error: для структури є лише =, а не '+='
struct Point { int x, y; };
int main() { Point a = {1, 2}; Point b = a; a += b; return a.x; }
