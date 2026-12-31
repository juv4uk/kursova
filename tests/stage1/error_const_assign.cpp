// stage1-error: не можна змінювати const-змінну
int main() {
    const int value = 1;
    value = 2;
    return 0;
}
