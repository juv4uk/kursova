// expect-error: не можна перетворити 'const char*' на 'char*'
int main() { char* p = "abc"; return p[0]; }
