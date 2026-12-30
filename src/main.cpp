// Приклад до теми №29: вказівники, посилання, new/delete.
#include <cstdio>

#include "arena.hpp"

struct Point {
    double x;
    double y;
};

// Посилання: функція працює з тією самою ареною, без копії.
static Point* make_point(Arena& arena, double x, double y) {
    return arena.make<Point>(Point{x, y});
}

int main() {
    Arena arena(256);

    Point* a = make_point(arena, 1.0, 2.0);
    Point* b = make_point(arena, 3.0, 4.0);
    int* counter = arena.make<int>(42);

    std::printf("a = (%g, %g) @ %p\n", a->x, a->y, static_cast<void*>(a));
    std::printf("b = (%g, %g) @ %p\n", b->x, b->y, static_cast<void*>(b));
    std::printf("counter = %d, used %zu of %zu bytes\n", *counter, arena.used(),
                arena.capacity());

    arena.reset();
    std::printf("after reset: used %zu\n", arena.used());
    return 0;
}
