// stage1-error: не можна змінювати дані через const-вказівник
int main() {
    int value = 1;
    const int* read_only = &value;
    read_only[0] = 2;
    return 0;
}
