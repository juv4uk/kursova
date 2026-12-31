// expect-error: це вказівник на структуру: пиши ->
struct Point { int x, y; };
int main() { Point p = {1, 2}; Point* q = &p; return q.x; }
