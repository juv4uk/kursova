// Індексація масивів структур: локальні, глобальні, поля структур і вказівники.
struct Point {
    int x;
    int y;
};

struct Group {
    Point points[3];
    int tag;
};

Point global_points[2];

int main() {
    Point local_points[3];
    local_points[1].x = 7;
    local_points[2].y = 8;
    if (local_points[1].x != 7) return 1;
    if (local_points[2].y != 8) return 2;

    global_points[0].x = 11;
    global_points[1].y = 12;
    if (global_points[0].x != 11) return 3;
    if (global_points[1].y != 12) return 4;

    Group g;
    g.points[1].x = 21;
    g.points[2].y = 22;
    g.tag = 5;
    if (g.points[1].x != 21) return 5;
    if (g.points[2].y != 22) return 6;
    if (g.tag != 5) return 7;

    Point* p = local_points;
    p[2].x = 31;
    p[1].y = 32;
    if (local_points[2].x != 31) return 8;
    if (local_points[1].y != 32) return 9;
    return 0;
}
