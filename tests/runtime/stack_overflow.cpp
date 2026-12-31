// expect-stderr: переповнення стека
int depth(int n) { int local = n; int* p = &local; return depth(*p + 1); }
int main() { return depth(0); }
