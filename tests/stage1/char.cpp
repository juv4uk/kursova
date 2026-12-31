// char: звуження до знакового 8-бітного значення, інкремент і складене присвоєння.
extern "C" void print_i32(int value);

char next_char(char value) {
    return value + 1;
}

int main() {
    char letter = 65;
    print_i32(letter++);
    print_i32(letter);

    char wrapped = 255;
    print_i32(wrapped);
    wrapped += 2;
    print_i32(wrapped);

    return next_char(wrapped) - 2;
}
