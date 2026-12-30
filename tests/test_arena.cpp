#include <cstdint>
#include <cstdio>
#include <stdexcept>
#include <type_traits>
#include <utility>

#include "arena.hpp"

static int failures = 0;

#define CHECK(cond)                                                     \
    do {                                                                \
        if (!(cond)) {                                                  \
            std::fprintf(stderr, "%s:%d: CHECK(%s) failed\n", __FILE__, \
                         __LINE__, #cond);                              \
            ++failures;                                                 \
        }                                                               \
    } while (0)

static bool aligned(const void* p, std::size_t align) {
    return reinterpret_cast<std::uintptr_t>(p) % align == 0;
}

static_assert(!std::is_copy_constructible_v<Arena>);
static_assert(!std::is_copy_assignable_v<Arena>);
static_assert(std::is_nothrow_move_constructible_v<Arena>);
static_assert(std::is_nothrow_move_assignable_v<Arena>);

static void test_fresh() {
    Arena a(128);
    CHECK(a.capacity() == 128);
    CHECK(a.used() == 0);
    CHECK(a.remaining() == 128);
}

static void test_alignment() {
    Arena a(1024);
    for (std::size_t align : {1u, 2u, 8u, 16u, 64u}) {
        CHECK(a.alloc(1, 1) != nullptr);  // збиває вирівнювання
        void* p = a.alloc(3, align);
        CHECK(p != nullptr);
        CHECK(aligned(p, align));
    }
}

static void test_exhaust() {
    Arena a(32);
    CHECK(a.alloc(32, 1) != nullptr);
    CHECK(a.remaining() == 0);
    CHECK(a.alloc(1, 1) == nullptr);
    CHECK(a.used() == 32);  // невдале alloc нічого не змінює
}

static void test_reset() {
    Arena a(64);
    void* first = a.alloc(16, 1);
    a.alloc(16, 1);
    a.reset();
    CHECK(a.used() == 0);
    CHECK(a.alloc(16, 1) == first);
}

static void test_move() {
    Arena a(64);
    void* p = a.alloc(8, 8);
    Arena b(std::move(a));
    CHECK(b.capacity() == 64);
    CHECK(b.used() == 8);
    CHECK(a.capacity() == 0);
    CHECK(a.alloc(1, 1) == nullptr);

    Arena c(16);
    c = std::move(b);  // старий буфер c звільняється (ловить ASan)
    CHECK(c.capacity() == 64);
    CHECK(c.alloc(8, 8) != p);
}

static void test_make() {
    struct Pair {
        int a;
        long b;
    };
    Arena arena(64);
    Pair* p = arena.make<Pair>(Pair{7, 9});
    CHECK(p != nullptr);
    CHECK(aligned(p, alignof(Pair)));
    CHECK(p->a == 7 && p->b == 9);
}

static void test_bad_align() {
    Arena a(16);
    bool thrown = false;
    try {
        a.alloc(1, 3);
    } catch (const std::invalid_argument&) {
        thrown = true;
    }
    CHECK(thrown);
}

int main() {
    test_fresh();
    test_alignment();
    test_exhaust();
    test_reset();
    test_move();
    test_make();
    test_bad_align();
    if (failures == 0) {
        std::puts("test_arena: OK");
    }
    return failures == 0 ? 0 : 1;
}
