// Індексація типізованих вказівників: читання й запис p[i], складене присвоєння.
int g = 7;
int* gp = nullptr;

int main() {
    int a = 3;
    int* p = &a;
    if (p[0] != 3) return 1;
    p[0] = 9;
    if (a != 9) return 2;
    p[0] += 2;
    if (a != 11) return 3;
    if (p + 2 - p != 2) return 4;

    char c = 'x';
    char* q = &c;
    if (q[0] != 'x') return 5;
    q[0] = 'y';
    if (c != 'y') return 6;
    if (q + 1 - q != 1) return 7;

    const int* r = &a;
    if (r[0] != 11) return 8;

    gp = &g;
    if (gp[0] != 7) return 9;
    gp[0] = 13;
    if (g != 13) return 10;

    return 0;
}
