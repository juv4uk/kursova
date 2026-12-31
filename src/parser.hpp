// Синтаксичний аналізатор (рекурсивний спуск) разом із перевіркою імен і типів.
// Вузли дерева, змінні й складені типи створюються в арені; символи — у пулі
// таблиці символів.
#pragma once

#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "ast.hpp"
#include "chunk_arena.hpp"
#include "lexer.hpp"
#include "symtab.hpp"
#include "types.hpp"

namespace kcc {

class Parser {
public:
    // tokens — прелюдія і програма користувача поспіль; user_start — індекс
    // першого токена користувача (функції до нього позначаються як runtime).
    Parser(const std::vector<Token>& tokens, std::size_t user_start, ChunkArena& arena);
    Program parse_program();

    const PoolStats& symbol_stats() const { return syms_.symbol_stats(); }

private:
    // токени
    const Token& peek(std::size_t ahead = 0) const;
    const Token& advance();
    bool check(Tok k) const { return peek().kind == k; }
    bool match(Tok k);
    const Token& expect(Tok k, const char* what);
    [[noreturn]] void error_at(SrcLoc loc, const std::string& msg) const;

    // типи й декларатори
    bool at_type() const { return is_type_start(0); }
    bool is_type_start(std::size_t ahead) const;  // int, bool, void, const, struct або ім'я структури
    const Type* parse_base_type();
    const Type* parse_pointer_suffix(const Type* t);
    const Type* parse_type_id();                          // базовий тип + '*' (без імені, без '&')
    const Type* parse_declarator_type(const Type* base);  // '*'... ['&']
    // [N][M]... після імені; повертає true, якщо перший розмір порожній: a[]
    bool parse_array_dims(std::vector<std::uint32_t>& dims);
    const Type* apply_dims(const Type* elem, const std::vector<std::uint32_t>& dims, std::size_t from, SrcLoc loc);
    // Тип змінної-масиву разом з ініціалізатором {...} (або без нього).
    const Type* parse_array_var(const Type* elem, const Token& name, std::vector<InitItem>& items, bool global);
    // Список {...} для масиву чи структури agg (масив з count == 0 — розмір рахуємо).
    std::uint32_t parse_init_list(const Type* agg, std::uint32_t base, std::vector<InitItem>& items, bool global,
                                  bool braced);
    // Структура після імені змінної: = {...}, {...} або = інша_структура (copy_src).
    void parse_struct_init(const Type* t, const Token& name, std::vector<InitItem>& items, bool global, Expr** copy_src);
    void parse_struct();  // struct S { ... }; або struct S;
    void parse_enum();    // enum E { A, B = 5, C };
    Stmt* parse_switch();
    StructInfo* struct_named(std::string_view name);  // знайти або створити неповну
    void require_complete(const Type* t, SrcLoc loc) const;
    void check_not_struct_name(std::string_view name, SrcLoc loc) const;
    Expr* make_member(Expr* e, const Token& op);

    // верхній рівень
    void parse_top_level(std::vector<FuncDecl*>& funcs);
    void parse_function(const Type* ret, const Token& name, bool extern_c, std::vector<FuncDecl*>& funcs);
    void parse_globals(const Type* base, const Type* first_type, const Token& first_name);
    std::optional<std::int32_t> eval_const(const Expr* e) const;

    // інструкції
    Block* parse_block(bool new_scope);
    Stmt* parse_stmt();
    Stmt* parse_var_decl();
    Stmt* parse_if();
    Stmt* parse_while();
    Stmt* parse_for();
    Stmt* parse_return();
    Stmt* parse_delete();

    // вирази (від найнижчого пріоритету)
    Expr* parse_expr();
    Expr* parse_assign();
    Expr* parse_conditional();
    Expr* parse_or();
    Expr* parse_and();
    Expr* parse_bitor();
    Expr* parse_bitxor();
    Expr* parse_bitand();
    Expr* parse_equality();
    Expr* parse_relational();
    Expr* parse_shift();
    Expr* parse_additive();
    Expr* parse_multiplicative();
    Expr* parse_unary();           // з перетворенням масиву на вказівник
    Expr* parse_unary_operand();   // без нього: операнд & і sizeof
    Expr* parse_sizeof(SrcLoc loc);
    Expr* parse_postfix();
    Expr* parse_primary();
    Expr* parse_new(SrcLoc loc);
    Expr* parse_builtin(const Token& name);

    // типізація
    Expr* make_binary(Tok op, Expr* l, Expr* r, SrcLoc loc);
    Expr* make_var_ref(LocalVar* v, SrcLoc loc);
    Expr* make_deref(Expr* ptr, SrcLoc loc, bool from_reference = false);
    Expr* make_addr_of(Expr* lvalue, SrcLoc loc);
    Expr* make_cast(Expr* e, const Type* to);
    Expr* decay(Expr* e);
    Expr* string_literal(const Token& first);  // "..." "..." -> прихований глобальний const char[N]
    std::string read_string_literal();         // поспіль ідучі "..." "..." як один рядок
    bool const_address(const Expr* e, const LocalVar*& var) const;  // &глобальна або "рядок"
    Expr* convert(Expr* e, const Type* to, const char* where);
    Expr* bind_reference(Expr* e, const Type* ref_type, const char* where);
    bool is_lvalue(const Expr* e) const;
    void require_lvalue(const Expr* e, const char* what) const;
    void require_modifiable(const Expr* e, const char* what) const;
    void require_value(const Expr* e) const;
    void require_scalar(const Expr* e, const char* where) const;
    LocalVar* new_local(std::string_view name, const Type* type, SrcLoc loc);
    FuncDecl* runtime_func(const char* name, SrcLoc loc);

    template <class T>
    T* node() {
        return arena_.make<T>();
    }

    const std::vector<Token>& toks_;
    std::size_t pos_ = 0;
    std::size_t user_start_;
    ChunkArena& arena_;
    TypeTable types_;
    SymbolTable syms_;
    FuncDecl* current_func_ = nullptr;
    std::vector<LocalVar*> current_locals_;
    std::vector<LocalVar*> globals_;
    std::unordered_map<std::string_view, StructInfo*> structs_;
    std::unordered_map<std::string_view, LocalVar*> strings_;  // однакові рядки — одна копія
    int loop_depth_ = 0;
    int switch_depth_ = 0;
    std::unordered_map<std::string_view, EnumInfo*> enums_;
};

}  // namespace kcc
