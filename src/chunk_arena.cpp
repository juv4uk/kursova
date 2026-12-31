#include "chunk_arena.hpp"

#include <algorithm>

namespace kcc {

ChunkArena::ChunkArena(std::size_t chunk_size) : chunk_size_(std::max<std::size_t>(chunk_size, 256)) {}

ChunkArena::~ChunkArena() {
    run_destructors();
    free_chunks(head_);
}

ChunkArena::ChunkArena(ChunkArena&& other) noexcept
    : chunk_size_(other.chunk_size_),
      head_(std::exchange(other.head_, nullptr)),
      dtors_(std::exchange(other.dtors_, nullptr)),
      stats_(std::exchange(other.stats_, {})) {}

ChunkArena& ChunkArena::operator=(ChunkArena&& other) noexcept {
    if (this != &other) {
        run_destructors();
        free_chunks(head_);
        chunk_size_ = other.chunk_size_;
        head_ = std::exchange(other.head_, nullptr);
        dtors_ = std::exchange(other.dtors_, nullptr);
        stats_ = std::exchange(other.stats_, {});
    }
    return *this;
}

void* ChunkArena::allocate(std::size_t size, std::size_t align) {
    if (size == 0) size = 1;
    stats_.allocations++;
    if (head_) {
        if (void* p = head_->arena.alloc(size, align)) {
            stats_.bytes_used += size;
            return p;
        }
    }
    // Новий шматок: з запасом на вирівнювання, якщо запит більший за звичайний.
    const std::size_t capacity = std::max(chunk_size_, size + align);
    head_ = new Chunk{::Arena(capacity), head_};
    stats_.chunks++;
    stats_.bytes_reserved += capacity;
    void* p = head_->arena.alloc(size, align);
    stats_.bytes_used += size;
    return p;
}

std::string_view ChunkArena::copy_string(std::string_view s) {
    char* mem = static_cast<char*>(allocate(s.size() + 1, 1));
    if (!s.empty()) std::memcpy(mem, s.data(), s.size());
    mem[s.size()] = '\0';
    return {mem, s.size()};
}

void ChunkArena::register_destructor(void* obj, void (*fn)(void*)) {
    void* mem = allocate(sizeof(DtorRecord), alignof(DtorRecord));
    dtors_ = ::new (mem) DtorRecord{dtors_, fn, obj};
    stats_.destructors++;
}

void ChunkArena::run_destructors() {
    // Зворотний порядок створення — як у звичайних автоматичних об'єктів.
    for (DtorRecord* r = dtors_; r; r = r->next) r->destroy(r->object);
    dtors_ = nullptr;
}

void ChunkArena::free_chunks(Chunk* from) {
    while (from) {
        Chunk* next = from->next;
        delete from;  // ~Arena() віддає свій буфер через delete[]
        from = next;
    }
}

void ChunkArena::reset() {
    run_destructors();
    if (!head_) return;
    // Залишаємо найстаріший шматок (він у кінці списку), решту віддаємо.
    Chunk* oldest = head_;
    Chunk* prev = nullptr;
    while (oldest->next) {
        prev = oldest;
        oldest = oldest->next;
    }
    if (prev) {
        prev->next = nullptr;
        free_chunks(head_);
    }
    head_ = oldest;
    head_->arena.reset();
    stats_ = {};
    stats_.chunks = 1;
    stats_.bytes_reserved = head_->arena.capacity();
}

}  // namespace kcc
