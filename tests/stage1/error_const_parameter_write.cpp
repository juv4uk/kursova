// stage1-error: не можна змінювати const-змінну
void change(const int value) {
    value = 2;
}

int main() {
    change(1);
    return 0;
}
