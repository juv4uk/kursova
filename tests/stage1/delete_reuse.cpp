// Повторне використання блоків new/delete; delete nullptr — порожня операція.
int main() {
    int* a = new int[4];
    a[0] = 17;
    delete[] a;

    int* b = new int[4];
    if (b != a) return 1;
    b[0] = 23;
    if (b[0] != 23) return 2;
    delete[] b;

    int* c = new int(41);
    delete c;
    int* d = new int(42);
    if (d != c) return 3;
    if (*d != 42) return 4;
    delete d;
    int* null_pointer = nullptr;
    delete null_pointer;
    return 0;
}
