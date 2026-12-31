// expect-stderr: delete адреси, яку не повертав new
int main() { int a = 5; int* p = &a; delete p; return 0; }
