// Самодостатня HTML-сторінка для телефона: усе (wasm, код, JS) вшито в один
// файл, тож він відкривається з пам'яті телефона без сервера й інтернету.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace kcc {

struct Example {
    std::string name;
    std::string source;
};

// Сторінка з однією вже скомпільованою програмою.
std::string make_program_page(std::string_view name, std::string_view source,
                              const std::vector<std::uint8_t>& program_wasm, std::string_view wat);

// Сторінка з самим компілятором усередині (kcc, зібраний у wasm32):
// пишеш програму на телефоні, компілюєш і запускаєш там же.
std::string make_playground_page(const std::vector<std::uint8_t>& compiler_wasm,
                                 const std::vector<Example>& examples);

}  // namespace kcc
