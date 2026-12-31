// p += n і p -= n для типізованих вказівників: крок за розміром елемента.
int* global_pointer = nullptr;

int main() {
    int value = 17;
    int* pointer = &value;
    pointer += 2;
    if (pointer - &value != 2) return 1;
    pointer -= 2;
    if (pointer != &value) return 2;
    if ((pointer += 3) - &value != 3) return 3;
    if ((pointer -= 3) != &value) return 4;
    pointer += 0;
    if (pointer != &value) return 5;

    char letter = 65;
    char* letter_pointer = &letter;
    letter_pointer += 4;
    if (letter_pointer - &letter != 4) return 6;
    letter_pointer -= 4;
    if (letter_pointer != &letter) return 7;

    bool enabled = true;
    bool* enabled_pointer = &enabled;
    enabled_pointer += 1;
    if (enabled_pointer - &enabled != 1) return 8;
    enabled_pointer -= 1;
    if (enabled_pointer != &enabled) return 9;

    unsigned count = 3;
    unsigned* count_pointer = &count;
    count_pointer += 2;
    if (count_pointer - &count != 2) return 10;
    count_pointer -= 2;
    if (count_pointer != &count) return 11;

    global_pointer = &value;
    global_pointer += 3;
    if (global_pointer - &value != 3) return 12;
    global_pointer -= 3;
    if (global_pointer != &value) return 13;
    if ((global_pointer += 1) - &value != 1) return 14;
    if ((global_pointer -= 1) != &value) return 15;

    return 0;
}
