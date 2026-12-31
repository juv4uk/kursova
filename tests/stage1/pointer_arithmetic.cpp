// Арифметика типізованих вказівників: зсув за розміром елемента й різниця.
int main() {
    int value = 17;
    int* pointer = &value;
    int* one_past = pointer + 1;
    if (one_past - pointer != 1) return 1;
    int* one_past_reversed = 1 + pointer;
    if (one_past_reversed - pointer != 1) return 2;
    if (pointer + 0 != pointer) return 3;
    int* back = one_past - 1;
    if (back != pointer) return 4;
    if (pointer - pointer != 0) return 5;

    char letter = 65;
    char* letter_pointer = &letter;
    char* letter_end = letter_pointer + 1;
    if (letter_end - letter_pointer != 1) return 6;

    bool enabled = true;
    bool* enabled_pointer = &enabled;
    bool* enabled_end = 1 + enabled_pointer;
    if (enabled_end - enabled_pointer != 1) return 7;

    return 0;
}
