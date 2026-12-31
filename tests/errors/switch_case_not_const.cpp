// expect-error: мітка case має бути сталим виразом
int main() { int a = 1, x = 1; switch (x) { case a: return 1; } return 0; }
