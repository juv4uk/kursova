// stage1-error: несумісні типи вказівників
int main() {
    int* value = nullptr;
    char* text = value;
    return 0;
}
