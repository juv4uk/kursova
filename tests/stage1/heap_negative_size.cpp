// Від'ємний розмір new[] — та сама runtime-помилка, що у Stage 0.
int main() {
    int n = -1;
    int* p = new int[n];
    return p != nullptr;
}
