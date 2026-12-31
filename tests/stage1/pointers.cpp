// Вказівникові значення: nullptr, глобальне зберігання, параметри й результати.
int* global_pointer = nullptr;

int* keep_int_pointer(int* value) {
    return value;
}

void* keep_void_pointer(void* value) {
    return value;
}

int main() {
    int* local_pointer = nullptr;
    char* character_pointer = nullptr;

    if (keep_int_pointer(local_pointer) != nullptr) return 1;
    global_pointer = keep_int_pointer(local_pointer);
    if (global_pointer != nullptr) return 2;
    if (keep_void_pointer(character_pointer) != nullptr) return 3;
    if (global_pointer) return 4;
    return 0;
}
