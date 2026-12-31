// expect-error: ++/-- лише для int, char і вказівників
enum Color { RED, GREEN, BLUE };
int main() { Color c = RED; ++c; return c; }
