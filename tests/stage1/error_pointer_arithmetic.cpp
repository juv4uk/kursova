// stage1-error: неприпустиме додавання двох вказівників
int main() {
    int* left = nullptr;
    int* right = nullptr;
    return left + right;
}
