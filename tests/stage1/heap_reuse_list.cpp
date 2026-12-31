// First-fit шукає блок достатньої місткості й уміє вилучати не голову списку.
int main() {
    int* small_a = new int[1];
    int* large = new int[8];
    int* small_b = new int[1];

    delete[] large;
    delete[] small_a;

    int* reused_large = new int[4];
    if (reused_large != large) return 1;

    int* reused_small = new int[1];
    if (reused_small != small_a) return 2;

    reused_large[0] = 31;
    reused_small[0] = 17;
    if (reused_large[0] != 31 || reused_small[0] != 17) return 3;

    delete[] reused_large;
    delete[] reused_small;
    delete[] small_b;

    // Повторювані цикли не повинні просувати вершину купи щоразу.
    for (int i = 0; i < 256; ++i) {
        int* p = new int[32];
        p[0] = i;
        if (p[0] != i) return 4;
        delete[] p;
    }
    return 0;
}
