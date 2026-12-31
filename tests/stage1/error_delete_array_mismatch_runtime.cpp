// stage1-runtime-error: delete і delete[] не в парі з new і new[]
int main() {
    int* p = new int(7);
    delete[] p;
    return 0;
}
