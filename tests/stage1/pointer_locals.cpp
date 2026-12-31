// Локальні кадри, вкладені виклики й запис через типізовані вказівники.
int increase(int* target, int depth) {
    int current = *target;
    if (depth == 0) {
        *target = current + 1;
        return *target;
    }
    return increase(target, depth - 1);
}

int main() {
    int value = 40;
    int* pointer = &value;
    if (*pointer != 40) return 1;
    if (increase(pointer, 3) != 41 || value != 41) return 2;

    *pointer = 50;
    if (value != 50) return 3;

    *pointer += 1;
    if (value != 51) return 4;

    if (value++ != 51 || value != 52) return 5;

    char glyph = 255;
    char* character = &glyph;
    if (*character != -1) return 6;
    *character = 65;
    if (glyph != 65) return 7;

    bool enabled = false;
    bool* flag = &enabled;
    *flag = true;
    if (!enabled) return 8;

    return 0;
}
