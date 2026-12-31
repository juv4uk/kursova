// Присвоєння структури в поле структури (через змінну й через вказівник).
struct Buf { char* data; int len; int cap; };
struct Holder { Buf code; int tag; };

int main() {
    Buf a;
    a.len = 3;
    a.cap = 8;
    Holder h;
    h.tag = 1;
    h.code = a;
    if (h.code.len != 3) return 1;
    if (h.code.cap != 8) return 2;
    if (h.tag != 1) return 3;
    Holder* p = &h;
    Buf b;
    b.len = 5;
    p->code = b;
    if (h.code.len != 5) return 4;
    return 0;
}
