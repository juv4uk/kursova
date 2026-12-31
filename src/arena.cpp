#include "arena.hpp"

#include <cstdint>
#include <stdexcept>

Arena::Arena(std::size_t capacity)
    : buffer_(new std::byte[capacity]), capacity_(capacity) {}

Arena::~Arena() { delete[] buffer_; }

Arena::Arena(Arena&& other) noexcept
    : buffer_(std::exchange(other.buffer_, nullptr)),
      capacity_(std::exchange(other.capacity_, 0)),
      offset_(std::exchange(other.offset_, 0)) {}

Arena& Arena::operator=(Arena&& other) noexcept {
    if (this != &other) {
        delete[] buffer_;
        buffer_ = std::exchange(other.buffer_, nullptr);
        capacity_ = std::exchange(other.capacity_, 0);
        offset_ = std::exchange(other.offset_, 0);
    }
    return *this;
}

void* Arena::alloc(std::size_t size, std::size_t align) {
    if (align == 0 || (align & (align - 1)) != 0) {
#if defined(__cpp_exceptions) || defined(_CPPUNWIND)
        throw std::invalid_argument("Arena::alloc: align must be a power of two");
#else
        // Збірка без винятків (kcc у WebAssembly): одразу пастка.
        __builtin_trap();
#endif
    }
    if (buffer_ == nullptr) {
        return nullptr;
    }
    // new[] не обіцяє довільного вирівнювання початку буфера,
    // тому відступ рахуємо від справжньої адреси.
    const auto addr = reinterpret_cast<std::uintptr_t>(buffer_ + offset_);
    const std::size_t misalign = static_cast<std::size_t>(addr & (align - 1));
    const std::size_t padding = misalign == 0 ? 0 : align - misalign;
    const std::size_t free = capacity_ - offset_;
    if (padding > free || size > free - padding) {
        return nullptr;
    }
    std::byte* p = buffer_ + offset_ + padding;
    offset_ += padding + size;
    return p;
}
