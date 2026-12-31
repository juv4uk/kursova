// Структури Stage 1: оголошення, поля int/char/bool/вказівник, локальні й
// глобальні об'єкти, читання й запис через '.' та '->', адреса поля й
// структури, вказівник на структуру як параметр і результат функції.
struct Point {
    int x;
    int y;
    char tag;
    bool on;
    int* link;
};

struct Wide {
    char c;
    int n;
};

Point origin;
Point* current = nullptr;
int target = 42;

Point* pick(Point* p) {
    return p;
}

int total(Point* p) {
    return p->x + p->y;
}

int main() {
    Point p;
    p.x = 3;
    p.y = 4;
    p.tag = 'a';
    p.on = true;
    p.link = &target;
    if (p.x + p.y != 7) return 1;
    if (p.tag != 'a') return 2;
    if (!p.on) return 3;
    if (*p.link != 42) return 4;
    if (total(&p) != 7) return 5;
    if (total(pick(&p)) != 7) return 6;

    // Запис через вказівник на структуру.
    Point* q = &p;
    q->x = 10;
    if (p.x != 10) return 7;
    if (q->y != 4) return 8;
    q->tag = 'z';
    if (p.tag != 'z') return 9;
    q->on = false;
    if (p.on) return 10;

    // Складене присвоєння на полі.
    p.x += 5;
    if (p.x != 15) return 11;
    p.y = p.y + 1;
    if (p.y != 5) return 12;

    // Глобальна структура й глобальний вказівник на неї.
    origin.x = 1;
    origin.y = 2;
    origin.tag = 'o';
    origin.on = true;
    current = &origin;
    current->x = 20;
    if (origin.x != 20) return 13;
    if (current->tag != 'o') return 14;
    if (current->on != true) return 15;
    if (total(current) != 22) return 16;

    // Розкладка: char і int у одній структурі не збігаються за адресою.
    Wide w;
    w.c = 'k';
    w.n = 7;
    if (w.c != 'k') return 17;
    if (w.n != 7) return 18;
    if (w.n + w.c != 114) return 19;

    // Присвоєння повертає значення, як у C++.
    int got = (p.x = 9);
    if (got != 9) return 20;
    if (p.x != 9) return 21;
    return 0;
}
