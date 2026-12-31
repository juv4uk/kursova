// expect-error: '->' потребує вказівника на структуру, а маємо 'Point'
struct Point { int x, y; };
int main() { Point p = {1, 2}; return p->x; }
