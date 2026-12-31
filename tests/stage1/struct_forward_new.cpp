// Неповний тип struct Node;, поля через кому, new Node() і new Node(v).
struct Node;

struct Stack {
    Node* top;
    int size;
};

struct Node {
    int value;
    Node* below;
};

struct Point { int x, y; };

int main() {
    Stack s;
    s.top = nullptr;
    s.size = 0;

    Node* n = new Node();
    n->value = 5;
    n->below = s.top;
    s.top = n;
    s.size++;
    if (n->value != 5) return 1;
    if (n->below != nullptr) return 2;

    int* one = new int(7);
    if (*one != 7) return 3;
    delete one;

    Point p;
    p.x = 3;
    p.y = 4;
    if (p.x + p.y != 7) return 4;

    Point* q = new Point();
    if (q->x != 0) return 5;
    if (q->y != 0) return 6;
    q->x = 9;
    if (q->x != 9) return 7;

    delete n;
    delete q;
    return 0;
}
