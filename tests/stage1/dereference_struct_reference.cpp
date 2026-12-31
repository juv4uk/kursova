// Аргумент T& можна прив'язати до *pointer для сумісного T*.
struct Box {
    int value;
};

Box global_box;
Box* global_box_ptr = nullptr;

void increase(Box& box, int amount) {
    box.value += amount;
}

int main() {
    Box local_box;
    Box* local_box_ptr = &local_box;
    increase(*local_box_ptr, 7);
    if (local_box.value != 7) return 1;

    global_box_ptr = &global_box;
    increase(*global_box_ptr, 11);
    if (global_box.value != 11) return 2;
    return 0;
}
