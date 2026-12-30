// Аренний алокатор: один буфер, виділений через new[], роздається шматками
// з потрібним вирівнюванням і звільняється одним delete[] у деструкторі (RAII).
#pragma once

#include <cstddef>
#include <new>
#include <type_traits>
#include <utility>

class Arena {
public:
    explicit Arena(std::size_t capacity);
    ~Arena();

    // Буфер має одного власника: копіювати не можна, переміщувати можна.
    Arena(const Arena&) = delete;
    Arena& operator=(const Arena&) = delete;
    Arena(Arena&& other) noexcept;
    Arena& operator=(Arena&& other) noexcept;

    // Повертає size байтів з адресою, кратною align, або nullptr, якщо місця нема.
    // align має бути степенем двійки, інакше std::invalid_argument.
    void* alloc(std::size_t size, std::size_t align = alignof(std::max_align_t));

    // Будує T на місці (placement new). Деструктори арена не викликає,
    // тому дозволені лише тривіально знищувані типи.
    template <class T, class... Args>
    T* make(Args&&... args) {
        static_assert(std::is_trivially_destructible_v<T>,
                      "Arena::make: T must be trivially destructible");
        void* p = alloc(sizeof(T), alignof(T));
        return p ? new (p) T(std::forward<Args>(args)...) : nullptr;
    }

    // Забуває всі виділення: наступне alloc почне з початку буфера.
    void reset() noexcept { offset_ = 0; }

    std::size_t capacity() const noexcept { return capacity_; }
    std::size_t used() const noexcept { return offset_; }
    std::size_t remaining() const noexcept { return capacity_ - offset_; }

private:
    std::byte* buffer_ = nullptr;
    std::size_t capacity_ = 0;
    std::size_t offset_ = 0;
};
