// ChunkArena — арена, що росте шматками. Кожен шматок — це Arena
// (src/arena.hpp): один буфер new[], роздача з вирівнюванням, delete[] у
// деструкторі. ChunkArena додає до неї три речі, потрібні компілятору:
//  * коли шматок закінчився, береться новий (new Chunk), а не nullptr;
//  * об'єкти з нетривіальним деструктором дозволені: арена запам'ятовує, кого
//    знищити, і в своєму деструкторі викликає ~T() явно, у зворотному порядку;
//  * копії рядків і масивів (Span) у пам'яті арени.
// Тема 29: розміщувальний new, явний виклик деструктора, RAII, new/delete
// шматків і new[]/delete[] буферів усередині Arena.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <new>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include "arena.hpp"

namespace kcc {

// Невласницький вид на масив у пам'яті арени (вказівник + довжина).
template <class T>
class Span {
public:
    Span() = default;
    Span(T* data, std::size_t size) : data_(data), size_(size) {}

    T* begin() const { return data_; }
    T* end() const { return data_ + size_; }
    std::size_t size() const { return size_; }
    bool empty() const { return size_ == 0; }
    T& operator[](std::size_t i) const { return data_[i]; }

private:
    T* data_ = nullptr;
    std::size_t size_ = 0;
};

struct ArenaStats {
    std::size_t chunks = 0;          // скільки шматків (Arena) створено
    std::size_t bytes_reserved = 0;  // їхня сумарна місткість
    std::size_t bytes_used = 0;      // скільки байтів роздано на запити
    std::size_t allocations = 0;     // кількість allocate()
    std::size_t destructors = 0;     // зареєстровано нетривіальних деструкторів
};

class ChunkArena {
public:
    explicit ChunkArena(std::size_t chunk_size = 64 * 1024);
    ~ChunkArena();

    ChunkArena(const ChunkArena&) = delete;
    ChunkArena& operator=(const ChunkArena&) = delete;
    ChunkArena(ChunkArena&& other) noexcept;
    ChunkArena& operator=(ChunkArena&& other) noexcept;

    // Сира пам'ять: size байтів, вирівняна на align (степінь двійки).
    // Ніколи не повертає nullptr: бракує місця — береться новий шматок.
    void* allocate(std::size_t size, std::size_t align);

    // Створити T в арені (placement new). Нетривіальний деструктор буде
    // викликано явно, коли арена помре або її скинуть через reset().
    template <class T, class... Args>
    T* make(Args&&... args) {
        void* mem = allocate(sizeof(T), alignof(T));
        T* obj = ::new (mem) T(std::forward<Args>(args)...);
        if constexpr (!std::is_trivially_destructible_v<T>) {
            register_destructor(obj, [](void* p) { static_cast<T*>(p)->~T(); });
        }
        return obj;
    }

    // Скопіювати вектор у арену й повернути Span на копію.
    template <class T>
    Span<T> copy_array(const std::vector<T>& v) {
        static_assert(std::is_trivially_destructible_v<T>,
                      "елементи масиву в арені мають бути тривіально знищуваними");
        if (v.empty()) return {};
        T* mem = static_cast<T*>(allocate(sizeof(T) * v.size(), alignof(T)));
        for (std::size_t i = 0; i < v.size(); ++i) ::new (mem + i) T(v[i]);
        return {mem, v.size()};
    }

    // Скопіювати рядок у арену (з нулем у кінці) і повернути вид на нього.
    std::string_view copy_string(std::string_view s);

    // Викликати деструктори, звільнити всі шматки, крім першого, і скинути його.
    void reset();

    const ArenaStats& stats() const { return stats_; }

private:
    struct Chunk {
        ::Arena arena;  // шматок — звичайна Arena з src/arena.hpp
        Chunk* next;
    };
    struct DtorRecord {
        DtorRecord* next;
        void (*destroy)(void*);
        void* object;
    };

    void register_destructor(void* obj, void (*fn)(void*));
    void run_destructors();
    static void free_chunks(Chunk* from);

    std::size_t chunk_size_;
    Chunk* head_ = nullptr;        // поточний шматок (новіші — спереду)
    DtorRecord* dtors_ = nullptr;  // стек деструкторів (живе в самій арені)
    ArenaStats stats_;
};

}  // namespace kcc
