// stage1-error: не можна прив'язати звичайне посилання до const-змінної
void bump(int& value) {
    value += 1;
}

int main() {
    const int limit = 5;
    bump(limit);
    return 0;
}
