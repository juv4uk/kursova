// stage1-error: несумісні типи вказівників або втрата const
int main() {
    const int value = 1;
    int* writable = &value;
    return 0;
}
