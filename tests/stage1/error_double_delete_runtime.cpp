// stage1-runtime-error: подвійне звільнення: delete вже звільненого блоку
int main() {
    int* p = new int(1);
    delete p;
    delete p;
    return 0;
}
