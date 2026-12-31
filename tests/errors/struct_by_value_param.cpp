// expect-error: передавай за посиланням (const Point&) або вказівником
struct Point { int x, y; };
int len(Point p) { return p.x; }
int main() { return 0; }
