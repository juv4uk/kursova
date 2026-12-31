// bool*: типізоване nullptr, глобальне зберігання, параметр і результат.
bool* global_flag = nullptr;

bool* keep_bool_pointer(bool* value) {
    return value;
}

int main() {
    bool* local_flag = nullptr;
    if (keep_bool_pointer(local_flag) != nullptr) return 1;
    global_flag = keep_bool_pointer(local_flag);
    if (global_flag != nullptr) return 2;
    if (global_flag) return 3;
    return 0;
}
