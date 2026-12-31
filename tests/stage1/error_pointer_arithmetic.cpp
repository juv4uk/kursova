// stage1-error: вказівник не можна використовувати як число
int main() {
    int* value = nullptr;
    return value + 1;
}
