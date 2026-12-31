// stage1-error: несумісні типи вказівників або втрата const
void touch(char* s) {
    *s = 'x';
}

int main() {
    touch("const");
    return 0;
}
