// expect-error: не можна змінювати 'const int'
struct Point { int x, y; };
int main() { const Point c = {1, 2}; c.x = 5; return c.x; }
