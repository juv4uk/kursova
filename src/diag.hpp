// Позиції в коді й помилки компіляції.
//
// fail() — єдина точка, звідки компілятор повідомляє про помилку.
// Звичайна збірка кидає CompileError. Збірка в WebAssembly (для сторінки на
// телефоні) іде без винятків: fail() викликає функцію з JS, яка кидає вже
// JS-виняток, а сторінка створює свіжий екземпляр компілятора на кожну
// компіляцію, тож недозвільнена пам'ять старого екземпляра просто зникає.
#pragma once

#include <stdexcept>
#include <string>

namespace kcc {

struct SrcLoc {
    int line = 1;
    int col = 1;
};

class CompileError : public std::runtime_error {
public:
    CompileError(SrcLoc loc, const std::string& msg) : std::runtime_error(msg), loc_(loc) {}
    SrcLoc loc() const { return loc_; }

private:
    SrcLoc loc_;
};

[[noreturn]] void fail(SrcLoc loc, const std::string& msg);

}  // namespace kcc
