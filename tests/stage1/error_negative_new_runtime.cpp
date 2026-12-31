// stage1-runtime-error: від'ємний розмір масиву в new[]
int main() {
    int* p = new int[-1];
    return p[0];
}
