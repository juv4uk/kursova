// expect-error: не можна перетворити 'int' на 'Color'
enum Color { RED, GREEN, BLUE };
int main() { Color c = 1; return c; }
