// Структури: поля, вкладені структури й масиви в полях, . і ->, вказівник і
// посилання на структуру, неповний тип для списку, масиви структур, new S() /
// new S[n](), копіювання присвоєнням, глобальні структури зі списку {...}.
extern "C" void print_i32(int v);
extern "C" int putchar(int c);
void out(int v) { print_i32(v); putchar(10); }

struct Point { int x, y; };
struct Node;
struct List { Node* head; int size; };
struct Node { int value; Node* next; };
struct Rect { Point a; Point b; bool filled; int tags[3]; };

const Point origin = {0, 0};
Point corners[2] = {{1, 2}, {3, 4}};
Rect g_rect = {{1, 1}, {4, 5}, true, {7}};
List g_list;

int area(const Rect& r) { return (r.b.x - r.a.x) * (r.b.y - r.a.y); }
void move(Point* p, int dx, int dy) { p->x += dx; p->y += dy; }
void push(List& l, int v) {
    Node* n = new Node();
    n->value = v;
    n->next = l.head;
    l.head = n;
    l.size++;
}
int sum(const List* l) {
    int s = 0;
    for (Node* n = l->head; n != nullptr; n = n->next) s += n->value;
    return s;
}
void clear(List& l) {
    while (l.head) {
        Node* next = l.head->next;
        delete l.head;
        l.head = next;
    }
    l.size = 0;
}

int main() {
    Point p = {3, 4};
    out(p.x * 10 + p.y);
    move(&p, 1, -1);
    out(p.x * 10 + p.y);
    Point q = p;
    q.x = 100;
    out(p.x + q.x);
    q = origin;
    out(q.x + q.y);
    out(area(g_rect));
    out(g_rect.filled + g_rect.tags[0] + g_rect.tags[2]);
    Rect r = {};
    r.b = corners[1];
    out(area(r));
    out(corners[0].y + corners[1].x);
    Point* pp = &corners[1];
    (*pp).y = 9;
    out(corners[1].y);
    for (int i = 1; i <= 5; ++i) push(g_list, i * i);
    out(g_list.size);
    out(sum(&g_list));
    clear(g_list);
    out(g_list.head == nullptr);
    Point pts[3];
    for (int i = 0; i < 3; ++i) { pts[i].x = i; pts[i].y = i * 2; }
    out(pts[2].x + pts[2].y);
    Point* dyn = new Point[4]();
    dyn[3].y = 7;
    out(dyn[0].x + dyn[3].y);
    delete[] dyn;
    out(sizeof(Point) + sizeof(p) / sizeof(int));
    int* px = &p.x;
    *px = 55;
    out(p.x);
    Point& rp = pts[1];
    rp.x = 42;
    out(pts[1].x);
    Rect rr = g_rect;
    rr.tags[1] = 8;
    out(rr.tags[1] + g_rect.tags[1]);
    return 0;
}
