// sizeof: типи, масиви, елементи, рядкові літерали й відсутність побічних дій.
const char* names[] = {"int", "bool", "char"};
const char hex[] = "0123456789abcdef";
int calls = 0;

int side_effect() {
    calls += 1;
    return 9;
}

int main() {
    char word[] = "kcc";
    int value = 7;

    if (sizeof(char) != 1) return 1;
    if (sizeof(bool) != 1) return 2;
    if (sizeof(int) != 4) return 3;
    if (sizeof(unsigned int) != 4) return 4;
    if (sizeof(int*) != 4) return 5;

    if (sizeof("abc") != 4) return 6;
    if (sizeof("ab" "cd") != 5) return 7;
    if (sizeof(names) != 12) return 8;
    if (sizeof(names[0]) != 4) return 9;
    if (sizeof(hex) != 17) return 10;
    if (sizeof(word) != 4) return 11;
    if (sizeof(word[0]) != 1) return 12;
    if (sizeof(value) != 4) return 13;
    if (sizeof(value + 1) != 4) return 14;
    if (sizeof(side_effect()) != 4) return 15;
    if (calls != 0) return 16;
    return 0;
}
