// expect-error: вираз типу void не має значення
void nothing() {}
int main() { int x = nothing(); return x; }
