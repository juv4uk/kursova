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
    std::string input;  // що програма прочитає через getchar (з файлу поруч: name.in)
};

// Сторінка з однією вже скомпільованою програмою.
std::string make_program_page(std::string_view name, std::string_view source,
                              const std::vector<std::uint8_t>& program_wasm, std::string_view wat,
                              std::string_view input = {});

// Сторінка з самим компілятором усередині (kcc, зібраний у wasm32):
// пишеш програму на телефоні, компілюєш і запускаєш там же.
// build_info — рядок про збірку (час і коміт), сторінка показує його під заголовком.
std::string make_compiler_page(const std::vector<std::uint8_t>& compiler_wasm,
                                 const std::vector<Example>& examples, std::string_view build_info = {});

}  // namespace kcc
