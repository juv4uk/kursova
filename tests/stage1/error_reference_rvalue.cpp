// stage1-error: посилання прив'язується лише до змінної
void set(int& value) {
    value = 1;
}

int main() {
    set(5);
    return 0;
}
