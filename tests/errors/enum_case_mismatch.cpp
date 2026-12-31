// expect-error: мітка case типу 'Light' у switch по 'Color'
enum Color { RED, GREEN, BLUE };
enum Light { ON, OFF };
int main() { Color c = RED; switch (c) { case ON: return 1; default: return 0; } }
