// expect-error: оголошення просто в мітці case перестрибує наступна мітка
int main() { switch (1) { case 1: int y = 5; return y; case 2: return 2; } return 0; }
