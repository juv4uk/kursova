// stage1-error: не можна змінювати const-змінну
void change(const int& value) {
    value = 2;
}

int main() {
    int x = 1;
    change(x);
    return 0;
}
