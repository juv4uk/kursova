// stage1-error: незакритий рядок
extern "C" void print_i32(int value);

int main() {
    print_i32(1);
    const char* s = "oops;
    return 0;
}
