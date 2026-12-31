// expect-error: для enum є лише =, а не '+='
enum Color { RED, GREEN, BLUE };
int main() { Color c = RED; c += 1; return c; }
