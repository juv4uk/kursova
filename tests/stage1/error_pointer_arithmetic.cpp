// stage1-error: несумісні типи вказівників
int main() {
    int* value = nullptr;
    return value + 1;
}
