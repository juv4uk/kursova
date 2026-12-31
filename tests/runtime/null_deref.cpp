// expect-stderr: розіменування nullptr
int read(int* p) { return *p; }
int main() { return read(nullptr); }
