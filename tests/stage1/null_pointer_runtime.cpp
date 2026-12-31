// Розіменування типізованого нульового вказівника має дати runtime-помилку Stage 0.
int main() {
    int* pointer = nullptr;
    return *pointer;
}
