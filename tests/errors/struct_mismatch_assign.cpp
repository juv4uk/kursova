// expect-error: можна присвоїти лише іншу змінну того самого типу
struct Point { int x, y; };
struct Size { int w, h; };
int main() { Point a = {1, 2}; Size s = {3, 4}; a = s; return a.x; }
