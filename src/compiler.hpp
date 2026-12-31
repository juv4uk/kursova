// Повний конвеєр: текст -> токени -> дерево (в арені) -> WebAssembly.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "chunk_arena.hpp"
#include "pool.hpp"

namespace kcc {

struct CompileResult {
    std::vector<std::uint8_t> wasm;
    std::string wat;          // лише якщо want_wat
    ArenaStats arena;         // скільки пам'яті з'їли дерево й рядки
    PoolStats symbols;        // як працював пул символів
};

// Кидає CompileError (або викликає kcc_fail у wasm-збірці).
CompileResult compile(std::string_view source, bool want_wat);

}  // namespace kcc
