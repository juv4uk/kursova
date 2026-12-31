// Межі глобальних і локальних масивів — сталі арифметичні вирази.
const int BASE_WIDTH = 3;
const int GLOBAL_WIDTH = (BASE_WIDTH + 2) * 2;
int global_values[GLOBAL_WIDTH];

int main() {
    int local_values[BASE_WIDTH * 4];
    char local_bytes[BASE_WIDTH + 5];

    global_values[GLOBAL_WIDTH - 1] = 41;
    local_values[BASE_WIDTH * 4 - 1] = 42;
    local_bytes[BASE_WIDTH + 4] = 'Z';

    if (global_values[9] != 41) return 1;
    if (local_values[11] != 42) return 2;
    if (local_bytes[7] != 'Z') return 3;
    return 0;
}
