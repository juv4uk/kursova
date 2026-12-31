// Точки входу для збірки самого компілятора в wasm32 (сторінка «компілятор у браузері»).
// JS кладе текст програми в пам'ять (kcc_alloc), викликає kcc_compile і
// забирає результат через kcc_*_ptr / kcc_*_len.
#include <cstddef>
#include <cstdint>
#include <string>

#include "compiler.hpp"

#define KCC_EXPORT(name) __attribute__((export_name(#name)))

namespace {
kcc::CompileResult g_result;
std::string g_stats;
}  // namespace

extern "C" {

KCC_EXPORT(kcc_alloc) char* kcc_alloc(std::size_t n) { return new char[n]; }
KCC_EXPORT(kcc_free) void kcc_free(char* p) { delete[] p; }

KCC_EXPORT(kcc_compile) int kcc_compile(const char* src, std::size_t len, int want_wat) {
    g_result = kcc::compile(std::string_view(src, len), want_wat != 0);
    const auto& a = g_result.arena;
    const auto& s = g_result.symbols;
    g_stats = "{\"arena_chunks\":" + std::to_string(a.chunks) + ",\"arena_reserved\":" +
              std::to_string(a.bytes_reserved) + ",\"arena_used\":" + std::to_string(a.bytes_used) +
              ",\"arena_allocs\":" + std::to_string(a.allocations) + ",\"sym_peak\":" + std::to_string(s.peak) +
              ",\"sym_created\":" + std::to_string(s.created) + ",\"sym_blocks\":" + std::to_string(s.blocks) + "}";
    return 0;
}

KCC_EXPORT(kcc_wasm_ptr) const std::uint8_t* kcc_wasm_ptr() { return g_result.wasm.data(); }
KCC_EXPORT(kcc_wasm_len) std::size_t kcc_wasm_len() { return g_result.wasm.size(); }
KCC_EXPORT(kcc_wat_ptr) const char* kcc_wat_ptr() { return g_result.wat.data(); }
KCC_EXPORT(kcc_wat_len) std::size_t kcc_wat_len() { return g_result.wat.size(); }
KCC_EXPORT(kcc_stats_ptr) const char* kcc_stats_ptr() { return g_stats.data(); }
KCC_EXPORT(kcc_stats_len) std::size_t kcc_stats_len() { return g_stats.size(); }

// libc++ з пакета Ubuntu посилається на ці функції з operator new (bad_alloc),
// а збираємо без винятків. Якщо пам'ять скінчиться — пастка wasm.
void* __cxa_allocate_exception(std::size_t) { __builtin_trap(); }
void __cxa_throw(void*, void*, void (*)(void*)) { __builtin_trap(); }

}  // extern "C"
