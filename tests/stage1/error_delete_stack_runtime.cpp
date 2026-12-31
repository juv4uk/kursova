// stage1-runtime-error: delete адреси, яку не повертав new
int main() {
    int value = 7;
    int* p = &value;
    delete p;
    return 0;
}
