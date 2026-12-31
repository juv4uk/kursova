// stage1-error: несумісний тип посилання
void set(int& value) {
    value = 1;
}

int main() {
    char c = 0;
    set(c);
    return 0;
}
