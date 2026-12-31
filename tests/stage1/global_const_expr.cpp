// Сталі глобальні ініціалізатори з арифметикою та посиланнями на попередні const.
const int base_value = 40;
const int scaled_value = base_value * 3;
const int offset_value = 4 + scaled_value;
const int grouped_value = (offset_value - 2) * 2;
int computed_value = grouped_value + 1;
const int negative_value = -(3 + 4);

int main() {
    if (base_value != 40) return 1;
    if (scaled_value != 120) return 2;
    if (offset_value != 124) return 3;
    if (grouped_value != 244) return 4;
    if (computed_value != 245) return 5;
    if (negative_value != -7) return 6;
    return 0;
}
