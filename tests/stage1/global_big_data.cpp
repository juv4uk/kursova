// Глобальні дані понад колишню межу 4 КіБ: масив int на 2048 елементів
// і масив структур поруч (розкладка й адреси — як у Stage 0).
struct Pair {
    int a;
    int b;
};

int table[2048];
int extra[512];

int main() {
    table[0] = 5;
    table[2047] = 7;
    if (table[0] != 5) return 1;
    if (table[2047] != 7) return 2;
    int sum = 0;
    for (int i = 0; i < 2048; ++i) sum += table[i];
    if (sum != 12) return 3;
    for (int i = 0; i < 512; ++i) extra[i] = i;
    if (extra[0] != 0 || extra[511] != 511) return 4;
    if (table[0] != 5 || table[2047] != 7) return 5;
    return 0;
}
