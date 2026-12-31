// Запис через типізовані вказівники на глобальні int, bool і char.
int counter = 41;
bool enabled = false;
char glyph = 65;

void store_int(int* pointer, int value) {
    *pointer = value;
}

void store_bool(bool* pointer, bool value) {
    *pointer = value;
}

void store_char(char* pointer, int value) {
    *pointer = value;
}

int main() {
    store_int(&counter, 42);
    if (counter != 42) return 1;

    store_bool(&enabled, true);
    if (!enabled) return 2;

    store_char(&glyph, 255);
    if (glyph != -1) return 3;

    int* pointer = &counter;
    *pointer = counter + 1;
    if (counter != 43) return 4;
    int next_value = *pointer + 1;
    if (next_value != 44) return 5;
    *pointer + 1;  // звичайний вираз, не присвоєння
    return 0;
}
