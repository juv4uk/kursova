// expect-error: значення enum має бути сталим цілим виразом
int n = 3;
enum Size { SMALL = n };
int main() { return 0; }
