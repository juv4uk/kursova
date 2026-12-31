// ChunkArena: вирівнювання, великі виділення, явні деструктори, reset, переміщення.
#include <cstdint>
#include <string>
#include <vector>

#include "chunk_arena.hpp"
#include "check.hpp"

using kcc::ChunkArena;

namespace {

std::vector<int> g_destroyed;

struct Tracked {
    int id;
    std::string payload;  // нетривіальний член: арена мусить викликати ~Tracked
    explicit Tracked(int i) : id(i), payload(100, 'x') {}
    ~Tracked() { g_destroyed.push_back(id); }
};

struct alignas(64) Wide {
    char bytes[64];
};

bool aligned(const void* p, std::size_t a) { return reinterpret_cast<std::uintptr_t>(p) % a == 0; }

}  // namespace

int main() {
    {  // вирівнювання і тривіальні типи
        ChunkArena a(1024);
        char* c = a.make<char>('a');
        auto* d = a.make<double>(1.5);
        auto* w = a.make<Wide>();
        CHECK(*c == 'a');
        CHECK(*d == 1.5);
        CHECK(aligned(d, alignof(double)));
        CHECK(aligned(w, 64));
        CHECK(a.stats().destructors == 0);  // тривіальним деструктор не реєструється
    }

    {  // більше за шматок — окремий шматок
        ChunkArena a(256);
        void* big = a.allocate(10000, 16);
        CHECK(big != nullptr);
        CHECK(aligned(big, 16));
        CHECK(a.stats().bytes_reserved >= 10000);
        int* after = a.make<int>(7);
        CHECK(*after == 7);
    }

    {  // деструктори у зворотному порядку при знищенні арени
        g_destroyed.clear();
        {
            ChunkArena a(512);  // маленький шматок, щоб об'єкти розійшлися по кількох
            for (int i = 0; i < 10; ++i) a.make<Tracked>(i);
            CHECK(a.stats().destructors == 10);
            CHECK(a.stats().chunks > 1);
            CHECK(g_destroyed.empty());
        }
        CHECK(g_destroyed.size() == 10);
        bool reversed = true;
        for (int i = 0; i < 10 && reversed; ++i) reversed = g_destroyed[i] == 9 - i;
        CHECK(reversed);
    }

    {  // reset викликає деструктори і лишає один шматок
        g_destroyed.clear();
        ChunkArena a(512);
        for (int i = 0; i < 20; ++i) a.make<Tracked>(i);
        a.reset();
        CHECK(g_destroyed.size() == 20);
        CHECK(a.stats().chunks == 1);
        CHECK(a.stats().bytes_used == 0);
        Tracked* t = a.make<Tracked>(42);  // арена знову придатна
        CHECK(t->id == 42);
    }
    CHECK(g_destroyed.back() == 42);

    {  // рядки і масиви
        ChunkArena a;
        std::string tmp = "привіт";
        std::string_view s = a.copy_string(tmp);
        tmp.assign("зіпсовано");
        CHECK(s == "привіт");
        CHECK(s.data()[s.size()] == '\0');
        std::vector<int> v{1, 2, 3};
        kcc::Span<int> sp = a.copy_array(v);
        v[0] = 100;
        CHECK(sp.size() == 3 && sp[0] == 1 && sp[2] == 3);
        CHECK(a.copy_array(std::vector<int>{}).empty());
    }

    {  // переміщення передає володіння: деструктори викличе лише нова арена
        g_destroyed.clear();
        ChunkArena b;
        {
            ChunkArena a;
            a.make<Tracked>(1);
            b = std::move(a);
        }
        CHECK(g_destroyed.empty());
        ChunkArena c(std::move(b));
        CHECK(c.stats().destructors == 1);
    }
    CHECK(g_destroyed.size() == 1);

    return check_report("test_chunk_arena");
}
