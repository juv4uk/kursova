// stage1-error: локальне посилання не підтримується: посилання лише в параметрах
int main() {
    int x = 1;
    int& r = x;
    return r;
}
