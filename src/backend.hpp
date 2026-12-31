// Інтерфейс генератора коду. Зараз є одна реалізація — WebAssembly;
// інша ціль (ARM64, x86-64) підключається новим класом-нащадком.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "ast.hpp"

namespace kcc {

struct CodegenOutput {
    std::vector<std::uint8_t> binary;  // готовий модуль
    std::string text;                  // текстовий лістинг (для -S), якщо просили
};

class Backend {
public:
    virtual ~Backend() = default;
    virtual const char* name() const = 0;
    virtual CodegenOutput generate(const Program& program) = 0;
};

// Пише бінарний .wasm напряму (без wat2wasm та інших інструментів).
// with_text = true — паралельно будує текст у форматі WAT.
std::unique_ptr<Backend> make_wasm_backend(bool with_text);

}  // namespace kcc
