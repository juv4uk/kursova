// Фіксовані масиви: локальні, глобальні, поля структур, індексація.
extern "C" void print_i32(int value);

int global_values[4];

struct Pair {
    char tag[4];
    int value;
};

int main() {
    int local[3];
    local[0] = 1;
    local[1] = 2;
    local[2] = local[0] + local[1];
    if (local[2] != 3) return 1;

    global_values[0] = 5;
    global_values[3] = 7;
    if (global_values[0] + global_values[3] != 12) return 2;
    if (global_values[1] != 0) return 3;

    Pair p;
    p.value = 9;
    p.tag[0] = 'a';
    p.tag[1] = 'b';
    p.tag[2] = 0;
    if (p.value != 9) return 4;
    if (p.tag[0] != 'a') return 5;
    if (p.tag[1] != 'b') return 6;

    print_i32(local[2]);
    return 0;
}
