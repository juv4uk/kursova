// expect-error: поле 'x' повторюється
struct Point { int x; bool x; };
int main() { return 0; }
