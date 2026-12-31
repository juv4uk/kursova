// Глобальні int, bool і char: початкові значення, читання, присвоєння та ++/--.
extern "C" void print_i32(int value);

int counter = 4;
char letter = 65;
bool active = true;
int untouched;

int main() {
    print_i32(counter);
    counter += 3;
    print_i32(counter);

    print_i32(letter++);
    print_i32(letter);
    letter = 255;
    print_i32(letter);

    active = false;
    print_i32(active);

    untouched = counter + letter;
    print_i32(untouched);

    ++counter;
    --counter;
    print_i32(counter);
    return counter;
}
