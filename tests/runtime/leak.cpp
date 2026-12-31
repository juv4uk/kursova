// expect-stderr: не звільнено 2 блоків
// expect-exit: 3
int main() { int* a = new int(1); int* b = new int[10]; int* c = new int(2); delete c; return *a + b[0] + 2; }
