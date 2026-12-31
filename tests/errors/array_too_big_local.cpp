// expect-error: не влазить у стек на 64 КіБ
int main() { int a[20000]; a[0] = 1; return a[0]; }
