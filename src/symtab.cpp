#include "symtab.hpp"

namespace kcc {

namespace {
// Імена з лексера інтерновані, тож зазвичай вистачає порівняти адреси;
// рядок порівнюємо, лише коли ім'я прийшло не з лексера (рантайм-функції).
bool same_name(std::string_view a, std::string_view b) {
    return a.size() == b.size() && (a.data() == b.data() || a == b);
}
}  // namespace

SymbolTable::SymbolTable() { push_scope(); }  // глобальна область

SymbolTable::~SymbolTable() {
    while (current_) pop_scope();
}

void SymbolTable::push_scope() { current_ = scopes_.create(Scope{current_, nullptr}); }

void SymbolTable::pop_scope() {
    Scope* s = current_;
    for (Symbol* sym = s->symbols; sym;) {
        Symbol* next = sym->next;
        symbols_.destroy(sym);
        sym = next;
    }
    current_ = s->parent;
    scopes_.destroy(s);
}

bool SymbolTable::at_global_scope() const { return current_ && !current_->parent; }

Symbol* SymbolTable::find_in(const Scope* s, std::string_view name) const {
    for (Symbol* sym = s->symbols; sym; sym = sym->next)
        if (same_name(sym->name, name)) return sym;
    return nullptr;
}

Symbol* SymbolTable::add(Symbol sym) {
    if (find_in(current_, sym.name)) return nullptr;
    sym.next = current_->symbols;
    Symbol* p = symbols_.create(sym);
    current_->symbols = p;
    return p;
}

Symbol* SymbolTable::declare_var(std::string_view name, LocalVar* var) {
    return add(Symbol{name, SymKind::Var, var, nullptr, nullptr});
}

Symbol* SymbolTable::declare_func(std::string_view name, FuncDecl* f) {
    return add(Symbol{name, SymKind::Func, nullptr, f, nullptr});
}

Symbol* SymbolTable::lookup(std::string_view name) const {
    for (const Scope* s = current_; s; s = s->parent)
        if (Symbol* sym = find_in(s, name)) return sym;
    return nullptr;
}

}  // namespace kcc
