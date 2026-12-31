// new[] і delete[]: динамічний буфер, читання й запис через *.
int main() {
    int* numbers = new int[4];
    *numbers = 7;
    if (*numbers != 7) return 1;
    int* second = numbers + 1;
    *second = 9;
    if (*(second - 1) + *second != 16) return 2;

    char* text = new char[8];
    *text = 'A';
    if (*text != 65) return 3;
    char* end = text + 7;
    *end = 'Z';
    if (*end != 90) return 4;

    delete[] numbers;
    delete[] text;
    return 0;
}
