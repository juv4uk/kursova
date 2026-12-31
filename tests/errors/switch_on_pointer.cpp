// expect-error: switch потребує цілого, char або enum, а маємо 'int*'
int main() { int* p = nullptr; switch (p) { default: break; } return 0; }
