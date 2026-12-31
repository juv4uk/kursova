// Незмінні скаляри, const T* і перетворення T* -> const T*.
const int global_value = 19;
const char global_letter = 67;

int inspect_value(const int value) {
    return value;
}

int inspect_char(const char* value) {
    return *value;
}

int main() {
    const int local_value = 23;
    char mutable_letter = 'A';
    const char fixed_letter = 'B';
    const char* mutable_view = &mutable_letter;
    const char* fixed_view = &fixed_letter;

    if (inspect_value(global_value) != 19) return 1;
    if (inspect_value(local_value) != 23) return 2;
    if (inspect_char(mutable_view) != 65) return 3;
    if (inspect_char(fixed_view) != 66) return 4;
    if (inspect_char(&global_letter) != 67) return 5;
    return 0;
}
