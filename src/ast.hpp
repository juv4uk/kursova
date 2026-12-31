// Дерево розбору. Усі вузли створює ChunkArena::make (placement new), жоден вузол
// не має власного деструктора і не звільняється поштучно: дерево вмирає разом
// з ареною одним махом. Списки дітей — Span<T*> на масиви в тій самій арені.
#pragma once

#include <cstdint>
#include <string_view>

#include "chunk_arena.hpp"
#include "diag.hpp"
#include "lexer.hpp"
#include "types.hpp"

namespace kcc {

struct FuncDecl;

// ---------- вирази ----------
enum class ExprKind { IntLit, BoolLit, Var, Unary, Binary, Logical, Conditional, Assign, IncDec, Call };

struct Expr {
    ExprKind kind;
    const Type* type;
    SrcLoc loc;
};

struct IntLit : Expr {
    std::int32_t value;
};
struct BoolLit : Expr {
    bool value;
};
struct VarRef : Expr {
    std::string_view name;
    std::uint32_t local;  // номер локальної змінної у функції
};
struct Unary : Expr {
    Tok op;  // Plus, Minus, Not
    Expr* operand;
};
struct Binary : Expr {
    Tok op;  // + - * / % == != < <= > >=
    Expr* lhs;
    Expr* rhs;
};
struct Logical : Expr {
    Tok op;  // && ||
    Expr* lhs;
    Expr* rhs;
};
struct Conditional : Expr {  // cond ? a : b
    Expr* cond;
    Expr* then_value;
    Expr* else_value;
};
struct Assign : Expr {
    Tok op;  // = += -= *= /= %=
    VarRef* target;
    Expr* value;
};
struct IncDec : Expr {
    bool increment;
    bool prefix;
    VarRef* target;
};
struct Call : Expr {
    FuncDecl* callee;
    Span<Expr*> args;
};

// ---------- інструкції ----------
enum class StmtKind { Block, VarDecl, ExprStmt, If, While, For, Return, Break, Continue };

struct Stmt {
    StmtKind kind;
    SrcLoc loc;
};

struct Block : Stmt {
    Span<Stmt*> body;
};
struct VarDecl : Stmt {
    std::string_view name;
    const Type* type;
    std::uint32_t local;
    Expr* init;  // може бути nullptr
};
struct ExprStmt : Stmt {
    Expr* expr;
};
struct If : Stmt {
    Expr* cond;
    Stmt* then_branch;
    Stmt* else_branch;  // може бути nullptr
};
struct While : Stmt {
    Expr* cond;
    Stmt* body;
};
struct For : Stmt {
    Stmt* init;  // може бути nullptr
    Expr* cond;  // може бути nullptr
    Expr* step;  // може бути nullptr
    Stmt* body;
};
struct Return : Stmt {
    Expr* value;  // nullptr для void
};

// ---------- верхній рівень ----------
struct Param {
    std::string_view name;
    const Type* type;
};

struct FuncDecl {
    std::string_view name;
    const Type* ret;
    Span<Param> params;
    Block* body = nullptr;      // nullptr — лише оголошення (імпорт із JS)
    std::uint32_t num_locals = 0;  // параметри + локальні змінні
    bool used = false;          // чи викликається десь
    bool extern_c = false;
    SrcLoc loc;
};

struct Program {
    Span<FuncDecl*> funcs;  // у порядку першого оголошення
};

}  // namespace kcc
