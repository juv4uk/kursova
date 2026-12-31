// Типова помилка: new[] звільнено через delete замість delete[].
int main() {
    int* a = new int[8];
    a[0] = 1;
    delete a;  // має бути delete[] a;
    return 0;
}
