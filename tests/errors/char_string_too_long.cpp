// expect-error: рядок (5 Б з нулем у кінці) не влазить у масив на 3
int main() { char s[3] = "abcd"; return s[0]; }
