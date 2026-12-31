// expect-error: мітка case 2 повторюється
int main() { int x = 2; switch (x) { case 1: case 2: return 1; case 1 + 1: return 2; } return 0; }
