// Порівняння вказівників <, <=, >, >= — беззнакове, як у Stage 0.
extern "C" void print_i32(int value);

int main() {
    int arr[4];
    int* a = &arr[0];
    int* b = &arr[2];
    if (!(a < b)) return 1;
    if (!(b > a)) return 2;
    if (!(a <= a)) return 3;
    if (!(b >= a)) return 4;
    if (a >= b) return 5;
    int* p = a;
    int n = 0;
    while (p < a + 4) {
        ++n;
        ++p;
    }
    print_i32(n);
    if (n != 4) return 6;
    return 0;
}
