// Pool<T> — пул об'єктів фіксованого розміру зі списком вільних комірок.
//
// Тема 29: create() = placement new у вільну комірку, destroy() = явний
// виклик ~T() і повернення комірки в список. Пам'ять блоків береться через
// new Block і віддається delete у деструкторі пулу (RAII).
// Компілятор тримає тут символи таблиці символів: коли блок коду закінчується,
// його символи знищуються, а комірки одразу йдуть під символи наступного блоку.
#pragma once

#include <cassert>
#include <cstddef>
#include <new>
#include <utility>

namespace kcc {

struct PoolStats {
    std::size_t blocks = 0;   // скільки блоків виділено
    std::size_t live = 0;     // живих об'єктів зараз
    std::size_t peak = 0;     // найбільше живих одночасно
    std::size_t created = 0;  // усього create()
};

template <class T, std::size_t SlotsPerBlock = 64>
class Pool {
public:
    Pool() = default;
    ~Pool() {
        // Живі на цей момент об'єкти — помилка власника. Пул не знає, які
        // комірки зайняті, тому знищити їх не може; assert ловить це в Debug.
        assert(stats_.live == 0 && "Pool знищується з живими об'єктами");
        while (blocks_) {
            Block* next = blocks_->next;
            delete blocks_;
            blocks_ = next;
        }
    }

    Pool(const Pool&) = delete;
    Pool& operator=(const Pool&) = delete;

    template <class... Args>
    T* create(Args&&... args) {
        if (!free_) grow();
        Slot* s = free_;
        free_ = s->next;
        T* obj = ::new (static_cast<void*>(s->storage)) T(std::forward<Args>(args)...);
        stats_.live++;
        stats_.created++;
        if (stats_.live > stats_.peak) stats_.peak = stats_.live;
        return obj;
    }

    void destroy(T* obj) {
        if (!obj) return;
        obj->~T();  // явний виклик деструктора
        Slot* s = reinterpret_cast<Slot*>(obj);
        s->next = free_;
        free_ = s;
        stats_.live--;
    }

    const PoolStats& stats() const { return stats_; }

private:
    union Slot {
        Slot* next;
        alignas(T) unsigned char storage[sizeof(T)];
    };
    struct Block {
        Block* next = nullptr;
        Slot slots[SlotsPerBlock];
    };

    void grow() {
        Block* b = new Block;
        b->next = blocks_;
        blocks_ = b;
        for (std::size_t i = SlotsPerBlock; i-- > 0;) {
            b->slots[i].next = free_;
            free_ = &b->slots[i];
        }
        stats_.blocks++;
    }

    Block* blocks_ = nullptr;
    Slot* free_ = nullptr;
    PoolStats stats_;
};

}  // namespace kcc
