// stage1-error: з вказівником можна лише += і -=
int main() {
    int value = 1;
    int* pointer = &value;
    pointer *= 2;
    return 0;
}
