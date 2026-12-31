// Синтаксичний аналізатор (рекурсивний спуск) разом із перевіркою імен і типів.
// Вузли дерева створюються в арені; символи — у пулі таблиці символів.
#pragma once

#include <vector>

#include "chunk_arena.hpp"
#include "ast.hpp"
#include "lexer.hpp"
#include "symtab.hpp"

namespace kcc {

class Parser {
public:
    Parser(const std::vector<Token>& tokens, ChunkArena& arena);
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

    // верхній рівень
    void parse_top_level(std::vector<FuncDecl*>& funcs);
    bool at_type() const;
    const Type* parse_type();

    // інструкції
    Block* parse_block(bool new_scope);
    Stmt* parse_stmt();
    Stmt* parse_var_decl();
    Stmt* parse_if();
    Stmt* parse_while();
    Stmt* parse_for();
    Stmt* parse_return();

    // вирази (від найнижчого пріоритету)
    Expr* parse_expr();
    Expr* parse_assign();
    Expr* parse_conditional();
    Expr* parse_or();
    Expr* parse_and();
    Expr* parse_equality();
    Expr* parse_relational();
    Expr* parse_additive();
    Expr* parse_multiplicative();
    Expr* parse_unary();
    Expr* parse_postfix();
    Expr* parse_primary();

    Expr* make_binary(Tok op, Expr* l, Expr* r, SrcLoc loc);
    VarRef* as_lvalue(Expr* e, const char* what);
    void require_value(Expr* e) const;
    std::uint32_t new_local();

    template <class T>
    T* node() {
        return arena_.make<T>();
    }

    const std::vector<Token>& toks_;
    std::size_t pos_ = 0;
    ChunkArena& arena_;
    SymbolTable syms_;
    FuncDecl* current_func_ = nullptr;
    int loop_depth_ = 0;
};

}  // namespace kcc
