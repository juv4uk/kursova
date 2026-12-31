// Дерево розбору. Усі вузли створює ChunkArena::make (placement new), жоден
// вузол не має власного деструктора і не звільняється поштучно: дерево вмирає
// разом з ареною одним махом. Списки дітей — Span<T*> на масиви в тій самій арені.
#pragma once

#include <cstdint>
#include <string_view>

#include "chunk_arena.hpp"
#include "diag.hpp"
#include "lexer.hpp"
#include "types.hpp"

namespace kcc {

struct FuncDecl;
struct Expr;
struct LocalVar;

// Тіньовий стек програми (локальні масиви й змінні з узятою адресою).
inline constexpr std::uint32_t kShadowStackSize = 64 * 1024;

// Один елемент списку ініціалізації масиву {1, 2, 3}: куди класти (зміщення від
// початку масиву), якого типу елемент і що туди покласти. Пропущені елементи — нулі.
struct InitItem {
    std::uint32_t offset;
    const Type* type;
    Expr* value;               // для локального масиву
    std::int32_t const_value;  // для глобального: значення вже пораховане
    const LocalVar* addr_var = nullptr;  // глобальний: адреса цієї змінної + const_value
};

// Змінна: локальна, параметр або глобальна. Де вона житиме, вирішує генератор:
// у локалі wasm, якщо її адресу ніхто не бере, інакше — у кадрі на тіньовому
// стеку в лінійній пам'яті (глобальні — завжди в пам'яті, за сталою адресою).
struct LocalVar {
    std::string_view name;
    const Type* type;          // для посилання — Reference; зберігається як адреса
    bool addressed = false;    // хтось бере &x або прив'язує посилання
    bool is_global = false;
    bool is_param = false;
    std::uint32_t param_index = 0;
    std::int32_t const_init = 0;  // початкове значення глобальної змінної
    const LocalVar* init_addr = nullptr;  // або адреса іншої глобальної + const_init ("рядок")
    Span<InitItem> global_items;  // початкові елементи глобального масиву
    bool has_const_value = false; // const int N = 10; — N годиться для розміру масиву
    bool is_enumerator = false;   // A з enum { A, B }: лише стале значення, пам'яті не має
    std::int32_t const_value = 0;
    SrcLoc loc;
};

// ---------- вирази ----------
enum class ExprKind {
    IntLit, BoolLit, NullLit, Var, Unary, Binary, Logical, Conditional, Assign, IncDec, Call,
    AddrOf,       // &lvalue
    Deref,        // *ptr (lvalue)
    PtrAdd,       // ptr ± int, крок — розмір елемента
    PtrDiff,      // ptr - ptr, у елементах
    Cast,         // reinterpret_cast і неявні перетворення без зміни бітів
    Materialize,  // тимчасовий об'єкт для const T& з rvalue
    New,          // new T, new T(v), new T(), new T[n]
    Builtin,      // __builtin_*
    FieldAddr,    // адреса поля: адреса структури + стале зміщення
    StructCopy,   // a = b для структур: копія байтів, значення немає (void)
};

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
    LocalVar* var;  // для змінної-посилання тип вузла — вказівник на referent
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
    Tok op;        // = += -= *= /= %=
    Expr* target;  // lvalue: VarRef або Deref
    Expr* value;
};
struct IncDec : Expr {
    bool increment;
    bool prefix;
    Expr* target;  // lvalue типу int або вказівник
};
struct Call : Expr {
    FuncDecl* callee;
    Span<Expr*> args;  // параметри-посилання вже перетворено на адреси
};
struct AddrOf : Expr {
    Expr* operand;  // lvalue
    bool decay;     // неявне перетворення масиву на вказівник на перший елемент
};
struct Deref : Expr {
    Expr* pointer;
    bool from_reference;  // неявне розіменування змінної-посилання: без перевірки на nullptr
};
struct PtrAdd : Expr {
    Expr* pointer;
    Expr* offset;
    bool subtract;
};
struct PtrDiff : Expr {
    Expr* lhs;
    Expr* rhs;
};
struct Cast : Expr {
    Expr* operand;
};
struct Materialize : Expr {
    LocalVar* temp;  // прихована змінна в кадрі
    Expr* value;
};
struct NewExpr : Expr {
    const Type* elem;
    Expr* count;  // nullptr для new T
    Expr* init;   // new T(v)
    bool zero;    // new T() і new T[n]()
    FuncDecl* allocator;
    FuncDecl* zero_fill;
};
struct FieldAddr : Expr {  // тип — вказівник на поле
    Expr* base;               // вказівник на структуру
    std::uint32_t offset;
    bool check_null;          // p->x перевіряє p на nullptr, s.x — ні
};
struct StructCopy : Expr {
    Expr* target;  // lvalue структури
    Expr* source;  // lvalue того самого типу
    FuncDecl* copier;
};
enum class BuiltinKind { MemorySize, MemoryGrow, HeapBase };
struct Builtin : Expr {
    BuiltinKind which;
    Expr* arg;  // для MemoryGrow
};

// ---------- інструкції ----------
enum class StmtKind { Block, VarDecl, ExprStmt, If, While, For, Return, Break, Continue, Delete, Switch };

struct Stmt {
    StmtKind kind;
    SrcLoc loc;
};

struct Block : Stmt {
    Span<Stmt*> body;
};
struct VarDecl : Stmt {
    LocalVar* var;
    Expr* init;  // може бути nullptr; для посилання — адреса
    // Для масиву: явні елементи; решту масиву спершу заповнює нулями zero_fill.
    Span<InitItem> items;
    FuncDecl* zero_fill;  // nullptr, якщо всі елементи задано явно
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
// Одна мітка switch (case N: або default:) і інструкції після неї до наступної.
// Без break виконання провалюється в наступну мітку, як у C++.
struct SwitchCase {
    bool is_default;
    std::int32_t value;
    Span<Stmt*> body;
};
struct SwitchStmt : Stmt {
    Expr* cond;
    Span<SwitchCase> cases;  // у порядку появи в тексті
};
struct DeleteStmt : Stmt {
    Expr* pointer;
    bool array;
    FuncDecl* deallocator;
};

// ---------- верхній рівень ----------
struct FuncDecl {
    std::string_view name;
    const Type* ret;
    Span<const Type*> param_types;
    Span<LocalVar*> params;   // заповнюються з визначення
    Span<LocalVar*> locals;   // усі змінні функції: параметри, локальні, тимчасові
    Block* body = nullptr;    // nullptr — лише оголошення (імпорт із JS)
    bool used = false;        // чи викликається десь
    bool extern_c = false;
    bool runtime = false;     // з вбудованого рантайму (прелюдії)
    SrcLoc loc;
};

struct Program {
    Span<FuncDecl*> funcs;    // у порядку першого оголошення
    Span<LocalVar*> globals;
    FuncDecl* main = nullptr;
    FuncDecl* runtime_error = nullptr;  // імпорт kcc_runtime_error
    Span<FuncDecl*> heap_exports;       // статистика купи для сторінки
};

}  // namespace kcc
