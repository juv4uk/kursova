// Злиття суміжних вільних блоків: звільнені сусіди дають місце блоку, більшому
// за кожного з них окремо, і купа не росте. new int[2] займає 16 байтів,
// new int[4] — 24, new int[10] — 48, new int[34] — 144 (разом із заголовком).
// expect-exit: 0
int main() {
    // Злиття з попереднім: a звільнено раніше, b стає його продовженням.
    int* a = new int[2];
    int* b = new int[2];
    int* guard = new int[2];
    delete[] a;
    delete[] b;
    int* ab = new int[4];
    if (ab != a) return 1;
    ab[3] = 7;
    if (ab[3] != 7) return 2;
    delete[] ab;

    // Злиття з наступним: q звільнено раніше, p поглинає його.
    int* p = new int[2];
    int* q = new int[2];
    if (p != a || q != a + 4) return 3;
    delete[] q;
    delete[] p;
    int* pq = new int[4];
    if (pq != a) return 4;
    delete[] pq;

    // Злиття з обома сусідами: v заповнює проміжок між u і w.
    int* u = new int[10];
    int* v = new int[10];
    int* w = new int[10];
    int* guard2 = new int[10];
    delete[] u;
    delete[] w;
    delete[] v;
    int* uvw = new int[34];
    if (uvw != u) return 5;
    uvw[33] = 9;
    if (uvw[33] != 9) return 6;

    // Цикл фрагментації: без злиття кожне new int[4] брало б нове місце
    // з вершини купи.
    for (int i = 0; i < 200; ++i) {
        int* m = new int[2];
        int* n = new int[2];
        delete[] m;
        delete[] n;
        int* big = new int[4];
        if (big != a) return 7;
        delete[] big;
    }

    delete[] uvw;
    delete[] guard2;
    delete[] guard;
    return 0;
}
