// Адреса елемента глобального й локального масиву структур.
struct Cell {
    int value;
};

Cell global_cells[3];

Cell* global_cell(int index) {
    return &global_cells[index];
}

int main() {
    Cell local_cells[2];
    Cell* global = global_cell(2);
    global->value = 41;
    if (global_cells[2].value != 41) return 1;

    Cell* local = &local_cells[1];
    local->value = 73;
    if (local_cells[1].value != 73) return 2;
    if (local_cells[0].value != 0) return 3;
    return 0;
}
