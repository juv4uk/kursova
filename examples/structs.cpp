// Структури: однозв'язний список і стек на ньому, точки й прямокутники.
// Вузли живуть на купі (new/delete), список передається за посиланням.
extern "C" void print_i32(int v);
extern "C" int putchar(int c);

void show(int v) {
    print_i32(v);
    putchar(' ');
}

struct Node;  // неповний тип: на нього вже можна вказувати

struct Stack {
    Node* top;
    int size;
};

struct Node {
    int value;
    Node* below;
};

void push(Stack& s, int v) {
    Node* n = new Node();
    n->value = v;
    n->below = s.top;
    s.top = n;
    s.size++;
}

int pop(Stack& s) {
    Node* n = s.top;
    int v = n->value;
    s.top = n->below;
    s.size--;
    delete n;
    return v;
}

struct Point {
    int x, y;
};

struct Rect {
    Point min, max;
};

int area(const Rect& r) { return (r.max.x - r.min.x) * (r.max.y - r.min.y); }

void grow(Rect* r, int by) {
    r->min.x -= by;
    r->min.y -= by;
    r->max.x += by;
    r->max.y += by;
}

int main() {
    Stack s = {};  // порожній: top == nullptr, size == 0
    for (int i = 1; i <= 5; ++i) push(s, i * 10);
    show(s.size);
    while (s.size > 0) show(pop(s));
    putchar('\n');

    Rect rooms[] = {{{0, 0}, {4, 3}}, {{1, 1}, {3, 2}}};
    for (int i = 0; i < 2; ++i) show(area(rooms[i]));
    Rect big = rooms[1];  // копія
    grow(&big, 1);
    show(area(big));
    show(area(rooms[1]));  // оригінал не змінився
    putchar('\n');
    return 0;
}
