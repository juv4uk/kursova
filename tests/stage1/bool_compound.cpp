// Арифметичне складене присвоєння bool просуває операнд і конвертує назад у bool.
int main() {
    bool value = true;
    value += 0;
    if (!value) return 1;

    value += 1;
    if (!value) return 2;

    value -= 1;
    if (value) return 3;

    value *= 7;
    if (value) return 4;

    value += 7;
    if (!value) return 5;

    value /= 2;
    if (!value) return 6;

    value %= 2;
    if (value) return 7;
    return 0;
}
