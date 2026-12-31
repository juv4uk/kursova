// Адреси глобальних int, bool і char та читання через типізований вказівник.
extern "C" void print_i32(int value);

int counter = 41;
bool active = true;
char letter = 255;

int* saved_counter = nullptr;

int read_int(int* pointer) {
    return *pointer;
}

bool read_bool(bool* pointer) {
    return *pointer;
}

char read_char(char* pointer) {
    return *pointer;
}

int main() {
    int* local_pointer = &counter;
    saved_counter = local_pointer;
    print_i32(read_int(saved_counter));
    print_i32(read_bool(&active));
    print_i32(read_char(&letter));
    ++counter;
    print_i32(read_int(local_pointer));
    return read_int(&counter) - 42;
}
