// stage1-error: гілки ?: мають несумісні типи вказівників
int main() {
    int x = 1;
    int* p = &x;
    char c = 'a';
    char* q = &c;
    int* r = x ? p : q;
    return 0;
}
