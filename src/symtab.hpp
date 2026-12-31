// Таблиця символів: ланцюжок областей видимості.
// Символи й області живуть у Pool<>: вихід з блоку знищує його символи
// (явний виклик деструктора в Pool::destroy), і їхні комірки одразу
// перевикористовуються символами наступного блоку.
#pragma once

#include <cstdint>
#include <string_view>

#include "pool.hpp"
#include "types.hpp"

namespace kcc {

struct FuncDecl;

enum class SymKind { Var, Func };

struct Symbol {
    std::string_view name;  // інтернований: порівнюємо за адресою
    SymKind kind;
    const Type* type;
    std::uint32_t local;  // для змінних
    FuncDecl* func;       // для функцій
    Symbol* next;         // наступний символ тієї ж області
};

class SymbolTable {
public:
    SymbolTable();
    ~SymbolTable();
    SymbolTable(const SymbolTable&) = delete;
    SymbolTable& operator=(const SymbolTable&) = delete;

    void push_scope();
    void pop_scope();
    bool at_global_scope() const;

    // nullptr, якщо таке ім'я вже є в поточній області.
    Symbol* declare_var(std::string_view name, const Type* type, std::uint32_t local);
    Symbol* declare_func(std::string_view name, FuncDecl* f);
    Symbol* lookup(std::string_view name) const;

    const PoolStats& symbol_stats() const { return symbols_.stats(); }

    // RAII: область відкривається в конструкторі й закривається в деструкторі,
    // навіть якщо розбір перервано винятком.
    class ScopeGuard {
    public:
        explicit ScopeGuard(SymbolTable& t) : t_(t) { t_.push_scope(); }
        ~ScopeGuard() { t_.pop_scope(); }
        ScopeGuard(const ScopeGuard&) = delete;
        ScopeGuard& operator=(const ScopeGuard&) = delete;

    private:
        SymbolTable& t_;
    };

private:
    struct Scope {
        Scope* parent;
        Symbol* symbols;
    };

    Symbol* find_in(const Scope* s, std::string_view name) const;
    Symbol* add(Symbol sym);

    Pool<Symbol> symbols_;
    Pool<Scope> scopes_;
    Scope* current_ = nullptr;
};

}  // namespace kcc
