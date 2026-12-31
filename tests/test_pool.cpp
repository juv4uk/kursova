// Pool<T>: перевикористання комірок, явні деструктори, ріст блоками.
#include <string>
#include <vector>

#include "check.hpp"
#include "pool.hpp"

namespace {

int g_alive = 0;

struct Node {
    std::string name;
    explicit Node(std::string n) : name(std::move(n)) { ++g_alive; }
    ~Node() { --g_alive; }
};

}  // namespace

int main() {
    {
        kcc::Pool<Node, 8> pool;
        Node* a = pool.create("a");
        Node* b = pool.create("b");
        CHECK(g_alive == 2);
        CHECK(a->name == "a" && b->name == "b");
        CHECK(pool.stats().blocks == 1);

        pool.destroy(a);  // явний виклик ~Node()
        CHECK(g_alive == 1);
        Node* c = pool.create("c");
        CHECK(c == a);  // та сама комірка пішла під новий об'єкт
        pool.destroy(b);
        pool.destroy(c);
        pool.destroy(nullptr);  // як delete nullptr — нічого
        CHECK(g_alive == 0);
        CHECK(pool.stats().live == 0);
        CHECK(pool.stats().peak == 2);
    }

    {  // більше об'єктів, ніж влазить у блок
        kcc::Pool<Node, 8> pool;
        std::vector<Node*> v;
        for (int i = 0; i < 20; ++i) v.push_back(pool.create(std::to_string(i)));
        CHECK(pool.stats().blocks == 3);
        CHECK(g_alive == 20);
        bool ok = true;
        for (int i = 0; i < 20; ++i) ok = ok && v[i]->name == std::to_string(i);
        CHECK(ok);
        for (Node* n : v) pool.destroy(n);
        CHECK(g_alive == 0);
        for (int i = 0; i < 20; ++i) v[i] = pool.create("again");
        CHECK(pool.stats().blocks == 3);  // нових блоків не треба
        for (Node* n : v) pool.destroy(n);
    }
    CHECK(g_alive == 0);

    return check_report("test_pool");
}
