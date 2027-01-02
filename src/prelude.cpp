#include "prelude.hpp"

namespace kcc {

// Купа для new/delete у лінійній пам'яті wasm.
//
// Кожен блок має заголовок із двох int перед корисними даними:
//   h[0] — розмір блоку в байтах разом із заголовком (кратний 8);
//   h[1] — стан: kNewTag + вид (1 — new, 2 — new[]) або kFreeTag.
// Вільні блоки зв'язані в список, упорядкований за адресою: у першому int
// корисної частини лежить адреса наступного. new шукає перший вільний блок,
// що підходить (first fit), і за потреби відрізає від нього хвіст; інакше бере
// місце з вершини купи й, коли пам'яті бракує, просить нові сторінки через
// memory.grow. delete вставляє блок на його місце в списку й зливає його із
// сусідами, що лежать у пам'яті впритул.
// delete перевіряє заголовок: так ловляться подвійне звільнення, delete чужої
// адреси і плутанина delete / delete[]. Лічильники живих блоків дають звіт
// про витоки після main.
const char* const kPreludeSource = R"KCC(
extern "C" void kcc_runtime_error(int code);

const int kNewTag = 1262698496;
const int kFreeTag = 1262702318;

int __kcc_heap_top = 0;
int* __kcc_free_list = nullptr;
int __kcc_live_blocks = 0;
int __kcc_live_bytes = 0;
int __kcc_total_allocs = 0;

int* __kcc_new(int bytes, int kind) {
    if (bytes < 0) kcc_runtime_error(7);
    int size = (bytes + 8 + 7) / 8 * 8;
    if (size < 16) size = 16;

    int* prev = nullptr;
    int* p = __kcc_free_list;
    while (p != nullptr) {
        int* h = p - 2;
        if (h[0] >= size) {
            int* next = reinterpret_cast<int*>(p[0]);
            if (h[0] - size >= 16) {
                int* tail = h + size / 4;
                tail[0] = h[0] - size;
                tail[1] = kFreeTag;
                tail[2] = reinterpret_cast<int>(next);
                next = tail + 2;
                h[0] = size;
            }
            if (prev == nullptr) __kcc_free_list = next;
            else prev[0] = reinterpret_cast<int>(next);
            h[1] = kNewTag + kind;
            __kcc_live_blocks++;
            __kcc_live_bytes += h[0] - 8;
            __kcc_total_allocs++;
            return p;
        }
        prev = p;
        p = reinterpret_cast<int*>(p[0]);
    }

    if (__kcc_heap_top == 0) __kcc_heap_top = __builtin_heap_base();
    int top = __kcc_heap_top + size;
    int have = __builtin_memory_size() * 65536;
    if (top > have) {
        int pages = (top - have + 65535) / 65536;
        if (__builtin_memory_grow(pages) < 0) kcc_runtime_error(8);
    }
    int* h = reinterpret_cast<int*>(__kcc_heap_top);
    __kcc_heap_top = top;
    h[0] = size;
    h[1] = kNewTag + kind;
    __kcc_live_blocks++;
    __kcc_live_bytes += size - 8;
    __kcc_total_allocs++;
    return h + 2;
}

void __kcc_delete(int* p, int kind) {
    if (p == nullptr) return;
    int addr = reinterpret_cast<int>(p);
    if (__kcc_heap_top == 0 || addr < __builtin_heap_base() + 8 || addr >= __kcc_heap_top || addr % 8 != 0)
        kcc_runtime_error(5);
    int* h = p - 2;
    if (h[1] == kFreeTag) kcc_runtime_error(4);
    if (h[1] != kNewTag + 1 && h[1] != kNewTag + 2) kcc_runtime_error(5);
    if (h[1] != kNewTag + kind) kcc_runtime_error(6);
    h[1] = kFreeTag;
    __kcc_live_blocks--;
    __kcc_live_bytes -= h[0] - 8;

    int* prev = nullptr;
    int* next = __kcc_free_list;
    while (next != nullptr && reinterpret_cast<int>(next) < addr) {
        prev = next;
        next = reinterpret_cast<int*>(next[0]);
    }
    if (next != nullptr && addr + h[0] == reinterpret_cast<int>(next)) {
        int* nh = next - 2;
        h[0] = h[0] + nh[0];
        next = reinterpret_cast<int*>(next[0]);
    }
    p[0] = reinterpret_cast<int>(next);
    if (prev == nullptr) {
        __kcc_free_list = p;
        return;
    }
    int* ph = prev - 2;
    if (reinterpret_cast<int>(prev) + ph[0] == addr) {
        ph[0] = ph[0] + h[0];
        prev[0] = reinterpret_cast<int>(next);
    } else {
        prev[0] = addr;
    }
}

void __kcc_zero(int* p, int bytes) {
    int words = bytes / 4;
    for (int i = 0; i < words; ++i) p[i] = 0;
    bool* b = reinterpret_cast<bool*>(p + words);
    for (int i = 0; i < bytes % 4; ++i) b[i] = false;
}

void __kcc_copy(int* dst, int* src, int bytes) {
    int words = bytes / 4;
    for (int i = 0; i < words; ++i) dst[i] = src[i];
    bool* d = reinterpret_cast<bool*>(dst + words);
    bool* s = reinterpret_cast<bool*>(src + words);
    for (int i = 0; i < bytes % 4; ++i) d[i] = s[i];
}

int __kcc_heap_live_blocks() { return __kcc_live_blocks; }
int __kcc_heap_live_bytes() { return __kcc_live_bytes; }
int __kcc_heap_total_allocs() { return __kcc_total_allocs; }
)KCC";

}  // namespace kcc
