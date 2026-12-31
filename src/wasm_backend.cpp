// Генерація WebAssembly (MVP, лише i32).
//
// int, bool, вказівники й посилання — усе це i32 (bool — 0 або 1, вказівник
// і посилання — адреса в лінійній пам'яті). Змінна живе в локалі wasm, поки
// ніхто не бере її адресу; інакше вона переїжджає в кадр функції на тіньовому
// стеку в лінійній пам'яті. Глобальні змінні лежать у пам'яті за сталими
// адресами, а початкові значення приходять секцією даних.
//
// Карта пам'яті:
//   [0, 16)                 — нічия: сюди вказує nullptr
//   [16, globals_end)       — глобальні змінні
//   [globals_end, heap)     — тіньовий стек (64 КіБ), росте вниз, $sp — вершина
//   [heap, ...)             — купа для new/delete (алокатор у прелюдії), росте
//                             через memory.grow
//
// Захист: перевірка переповнення стека в пролозі, перевірка nullptr при
// розіменуванні, «паливо» на зворотних переходах циклів, щоб нескінченний цикл
// не вішав сторінку. Помилки йдуть в імпорт env.kcc_runtime_error(code).
#include <algorithm>
#include <cassert>
#include <map>
#include <string>
#include <unordered_map>
#include <unordered_set>

#include "backend.hpp"

namespace kcc {

namespace {

enum : std::uint8_t {
    OP_UNREACHABLE = 0x00,
    OP_BLOCK = 0x02,
    OP_LOOP = 0x03,
    OP_IF = 0x04,
    OP_ELSE = 0x05,
    OP_END = 0x0b,
    OP_BR = 0x0c,
    OP_BR_IF = 0x0d,
    OP_RETURN = 0x0f,
    OP_CALL = 0x10,
    OP_DROP = 0x1a,
    OP_LOCAL_GET = 0x20,
    OP_LOCAL_SET = 0x21,
    OP_LOCAL_TEE = 0x22,
    OP_GLOBAL_GET = 0x23,
    OP_GLOBAL_SET = 0x24,
    OP_I32_LOAD = 0x28,
    OP_I32_LOAD8_S = 0x2c,
    OP_I32_LOAD8_U = 0x2d,
    OP_I32_STORE = 0x36,
    OP_I32_STORE8 = 0x3a,
    OP_MEMORY_SIZE = 0x3f,
    OP_MEMORY_GROW = 0x40,
    OP_I32_CONST = 0x41,
    OP_I32_EQZ = 0x45,
    OP_I32_EQ = 0x46,
    OP_I32_NE = 0x47,
    OP_I32_LT_S = 0x48,
    OP_I32_LT_U = 0x49,
    OP_I32_GT_S = 0x4a,
    OP_I32_GT_U = 0x4b,
    OP_I32_LE_S = 0x4c,
    OP_I32_LE_U = 0x4d,
    OP_I32_GE_S = 0x4e,
    OP_I32_GE_U = 0x4f,
    OP_I32_ADD = 0x6a,
    OP_I32_SUB = 0x6b,
    OP_I32_MUL = 0x6c,
    OP_I32_DIV_S = 0x6d,
    OP_I32_DIV_U = 0x6e,
    OP_I32_REM_S = 0x6f,
    OP_I32_REM_U = 0x70,
    OP_I32_AND = 0x71,
    OP_I32_OR = 0x72,
    OP_I32_XOR = 0x73,
    OP_I32_SHL = 0x74,
    OP_I32_SHR_S = 0x75,
    OP_I32_SHR_U = 0x76,
};
constexpr std::uint8_t kI32 = 0x7f;
constexpr std::uint8_t kEmptyBlock = 0x40;

// Коди помилок часу виконання (тексти — на сторінці й у node-запускачі).
enum RuntimeError : std::int32_t {
    kErrFuel = 1,         // цикл крутиться надто довго
    kErrStackOverflow = 2,
    kErrNullDeref = 3,
};

constexpr std::uint32_t kGlobalsStart = 16;
constexpr std::uint32_t kStackSize = kShadowStackSize;
constexpr std::int32_t kFuel = 1000000000;  // зворотних переходів циклів на один запуск
constexpr std::uint32_t kGlobalSp = 0;
constexpr std::uint32_t kGlobalFuel = 1;

using Bytes = std::vector<std::uint8_t>;

void put_u32(Bytes& b, std::uint32_t v) {  // unsigned LEB128
    do {
        std::uint8_t byte = v & 0x7f;
        v >>= 7;
        if (v) byte |= 0x80;
        b.push_back(byte);
    } while (v);
}

void put_s32(Bytes& b, std::int32_t v) {  // signed LEB128
    bool more = true;
    while (more) {
        std::uint8_t byte = v & 0x7f;
        v >>= 7;  // арифметичний зсув
        bool sign = (byte & 0x40) != 0;
        if ((v == 0 && !sign) || (v == -1 && sign))
            more = false;
        else
            byte |= 0x80;
        b.push_back(byte);
    }
}

void put_name(Bytes& b, std::string_view s) {
    put_u32(b, static_cast<std::uint32_t>(s.size()));
    b.insert(b.end(), s.begin(), s.end());
}

void put_section(Bytes& out, std::uint8_t id, const Bytes& payload) {
    out.push_back(id);
    put_u32(out, static_cast<std::uint32_t>(payload.size()));
    out.insert(out.end(), payload.begin(), payload.end());
}

const char* op_text(std::uint8_t op) {
    switch (op) {
        case OP_I32_EQ: return "i32.eq";
        case OP_I32_NE: return "i32.ne";
        case OP_I32_LT_S: return "i32.lt_s";
        case OP_I32_LT_U: return "i32.lt_u";
        case OP_I32_GT_S: return "i32.gt_s";
        case OP_I32_GT_U: return "i32.gt_u";
        case OP_I32_LE_S: return "i32.le_s";
        case OP_I32_LE_U: return "i32.le_u";
        case OP_I32_GE_S: return "i32.ge_s";
        case OP_I32_GE_U: return "i32.ge_u";
        case OP_I32_ADD: return "i32.add";
        case OP_I32_SUB: return "i32.sub";
        case OP_I32_MUL: return "i32.mul";
        case OP_I32_DIV_S: return "i32.div_s";
        case OP_I32_REM_S: return "i32.rem_s";
        case OP_I32_SHL: return "i32.shl";
        case OP_I32_SHR_S: return "i32.shr_s";
        case OP_I32_SHR_U: return "i32.shr_u";
        case OP_I32_DIV_U: return "i32.div_u";
        case OP_I32_REM_U: return "i32.rem_u";
        case OP_I32_AND: return "i32.and";
        case OP_I32_OR: return "i32.or";
        case OP_I32_XOR: return "i32.xor";
        case OP_I32_EQZ: return "i32.eqz";
        case OP_DROP: return "drop";
        case OP_RETURN: return "return";
        case OP_UNREACHABLE: return "unreachable";
    }
    return "?";
}

std::uint8_t arith_op(Tok t, bool unsigned_cmp) {
    switch (t) {
        case Tok::Plus: case Tok::PlusAssign: return OP_I32_ADD;
        case Tok::Minus: case Tok::MinusAssign: return OP_I32_SUB;
        case Tok::Star: case Tok::StarAssign: return OP_I32_MUL;
        case Tok::Slash: case Tok::SlashAssign: return unsigned_cmp ? OP_I32_DIV_U : OP_I32_DIV_S;
        case Tok::Percent: case Tok::PercentAssign: return unsigned_cmp ? OP_I32_REM_U : OP_I32_REM_S;
        case Tok::Amp: case Tok::AmpAssign: return OP_I32_AND;
        case Tok::Pipe: case Tok::PipeAssign: return OP_I32_OR;
        case Tok::Caret: case Tok::CaretAssign: return OP_I32_XOR;
        case Tok::Shl: case Tok::ShlAssign: return OP_I32_SHL;
        case Tok::Shr: case Tok::ShrAssign: return unsigned_cmp ? OP_I32_SHR_U : OP_I32_SHR_S;
        case Tok::Eq: return OP_I32_EQ;
        case Tok::Ne: return OP_I32_NE;
        case Tok::Lt: return unsigned_cmp ? OP_I32_LT_U : OP_I32_LT_S;
        case Tok::Le: return unsigned_cmp ? OP_I32_LE_U : OP_I32_LE_S;
        case Tok::Gt: return unsigned_cmp ? OP_I32_GT_U : OP_I32_GT_S;
        case Tok::Ge: return unsigned_cmp ? OP_I32_GE_U : OP_I32_GE_S;
        default: assert(false); return OP_UNREACHABLE;
    }
}

bool is_address(const Type* t) { return is_pointer(t) || is_nullptr(t); }

// Беззнакова операція: порівняння адрес; з unsigned — ділення, остача,
// порівняння; зсув >> — за типом лівого операнда.
bool unsigned_op(Tok op, const Type* lhs, const Type* rhs) {
    if (op == Tok::Shr || op == Tok::ShrAssign || op == Tok::Shl || op == Tok::ShlAssign) return is_uint(lhs);
    return is_address(lhs) || is_address(rhs) || is_uint(lhs) || is_uint(rhs);
}

// Скільки байтів займає змінна в пам'яті (посилання — адреса, 4 байти).
std::uint32_t storage_size(const Type* t) { return is_ref(t) ? 4 : size_of(t); }
std::uint32_t storage_align(const Type* t) { return is_ref(t) ? 4 : align_of(t); }
std::uint32_t align_up(std::uint32_t x, std::uint32_t a) { return (x + a - 1) / a * a; }

struct MemoryLayout {
    std::unordered_map<const LocalVar*, std::uint32_t> global_addr;
    Bytes data;  // вміст [kGlobalsStart, globals_end)
    std::uint32_t globals_end = kGlobalsStart;
    std::uint32_t stack_limit = 0;
    std::uint32_t stack_top = 0;
    std::uint32_t heap_base = 0;
    std::uint32_t pages = 1;
};

// ----------------------------------------------------------------- досяжність

class CallCollector {
public:
    std::unordered_set<const FuncDecl*> seen;
    std::vector<const FuncDecl*> stack;

    void add(const FuncDecl* f) {
        if (f && seen.insert(f).second) stack.push_back(f);
    }
    void stmt(const Stmt* s) {
        if (!s) return;
        switch (s->kind) {
            case StmtKind::Block:
                for (const Stmt* c : static_cast<const Block*>(s)->body) stmt(c);
                break;
            case StmtKind::VarDecl: {
                auto* d = static_cast<const VarDecl*>(s);
                expr(d->init);
                for (const InitItem& item : d->items) expr(item.value);
                add(d->zero_fill);
                break;
            }
            case StmtKind::ExprStmt: expr(static_cast<const ExprStmt*>(s)->expr); break;
            case StmtKind::If: {
                auto* i = static_cast<const If*>(s);
                expr(i->cond);
                stmt(i->then_branch);
                stmt(i->else_branch);
                break;
            }
            case StmtKind::While: {
                auto* w = static_cast<const While*>(s);
                expr(w->cond);
                stmt(w->body);
                break;
            }
            case StmtKind::For: {
                auto* f = static_cast<const For*>(s);
                stmt(f->init);
                expr(f->cond);
                expr(f->step);
                stmt(f->body);
                break;
            }
            case StmtKind::Return: expr(static_cast<const Return*>(s)->value); break;
            case StmtKind::Delete: {
                auto* d = static_cast<const DeleteStmt*>(s);
                expr(d->pointer);
                add(d->deallocator);
                break;
            }
            case StmtKind::Switch: {
                auto* sw = static_cast<const SwitchStmt*>(s);
                expr(sw->cond);
                for (const SwitchCase& c : sw->cases)
                    for (const Stmt* b : c.body) stmt(b);
                break;
            }
            case StmtKind::Break:
            case StmtKind::Continue: break;
        }
    }
    void expr(const Expr* e) {
        if (!e) return;
        switch (e->kind) {
            case ExprKind::IntLit:
            case ExprKind::BoolLit:
            case ExprKind::NullLit:
            case ExprKind::Var: break;
            case ExprKind::Unary: expr(static_cast<const Unary*>(e)->operand); break;
            case ExprKind::Binary: {
                auto* b = static_cast<const Binary*>(e);
                expr(b->lhs);
                expr(b->rhs);
                break;
            }
            case ExprKind::Logical: {
                auto* b = static_cast<const Logical*>(e);
                expr(b->lhs);
                expr(b->rhs);
                break;
            }
            case ExprKind::Conditional: {
                auto* c = static_cast<const Conditional*>(e);
                expr(c->cond);
                expr(c->then_value);
                expr(c->else_value);
                break;
            }
            case ExprKind::Assign: {
                auto* a = static_cast<const Assign*>(e);
                expr(a->target);
                expr(a->value);
                break;
            }
            case ExprKind::IncDec: expr(static_cast<const IncDec*>(e)->target); break;
            case ExprKind::Call: {
                auto* c = static_cast<const Call*>(e);
                add(c->callee);
                for (const Expr* a : c->args) expr(a);
                break;
            }
            case ExprKind::AddrOf: expr(static_cast<const AddrOf*>(e)->operand); break;
            case ExprKind::Deref: expr(static_cast<const Deref*>(e)->pointer); break;
            case ExprKind::PtrAdd: {
                auto* p = static_cast<const PtrAdd*>(e);
                expr(p->pointer);
                expr(p->offset);
                break;
            }
            case ExprKind::PtrDiff: {
                auto* p = static_cast<const PtrDiff*>(e);
                expr(p->lhs);
                expr(p->rhs);
                break;
            }
            case ExprKind::Cast: expr(static_cast<const Cast*>(e)->operand); break;
            case ExprKind::Materialize: expr(static_cast<const Materialize*>(e)->value); break;
            case ExprKind::FieldAddr: expr(static_cast<const FieldAddr*>(e)->base); break;
            case ExprKind::StructCopy: {
                auto* c = static_cast<const StructCopy*>(e);
                expr(c->target);
                expr(c->source);
                add(c->copier);
                break;
            }
            case ExprKind::New: {
                auto* n = static_cast<const NewExpr*>(e);
                expr(n->count);
                expr(n->init);
                add(n->allocator);
                add(n->zero_fill);
                break;
            }
            case ExprKind::Builtin: expr(static_cast<const Builtin*>(e)->arg); break;
        }
    }
};

// ----------------------------------------------------------------- тіло функції

struct Storage {
    bool in_memory;       // кадр (in_memory && !global) або глобальна змінна
    bool global;
    std::uint32_t index;  // номер локалі wasm, зміщення в кадрі або адреса
};

class FuncEmitter {
public:
    FuncEmitter(const std::unordered_map<const FuncDecl*, std::uint32_t>& index, const MemoryLayout& layout,
                const FuncDecl* runtime_error, bool with_text)
        : index_(index), layout_(layout), runtime_error_(runtime_error), with_text_(with_text) {}

    Bytes code;
    std::string text;
    std::uint32_t extra_locals = 0;  // локалі понад параметри
    std::uint32_t frame_size = 0;

    void emit_function(const FuncDecl& f) {
        ret_ = f.ret;
        depth_ = 1;
        const auto nparams = static_cast<std::uint32_t>(f.params.size());
        next_local_ = nparams;

        // Розкласти змінні: локалі wasm або кадр у пам'яті.
        for (const LocalVar* v : f.locals) {
            if (v->addressed) {
                frame_size = align_up(frame_size, storage_align(v->type));
                storage_[v] = Storage{true, false, frame_size};
                frame_size += storage_size(v->type);
            } else if (v->is_param) {
                storage_[v] = Storage{false, false, v->param_index};
            } else {
                storage_[v] = Storage{false, false, next_local_++};
            }
        }
        frame_size = (frame_size + 15) / 16 * 16;  // $sp лишається вирівняним на 16

        if (frame_size) {
            fp_ = next_local_++;
            line(";; пролог: кадр " + std::to_string(frame_size) + " Б на тіньовому стеку");
            global_op(OP_GLOBAL_GET, kGlobalSp);
            const_i32(static_cast<std::int32_t>(frame_size));
            op(OP_I32_SUB);
            local_op(OP_LOCAL_TEE, fp_);
            global_op(OP_GLOBAL_SET, kGlobalSp);
            // Порівняння зі знаком: великий кадр біля дна стека дає «від'ємну»
            // адресу (перехід через 0), і беззнакове порівняння її б пропустило.
            local_op(OP_LOCAL_GET, fp_);
            const_i32(static_cast<std::int32_t>(layout_.stack_limit));
            op(OP_I32_LT_S);
            runtime_check(kErrStackOverflow);
            for (const LocalVar* v : f.params) {
                const Storage& s = storage_.at(v);
                if (!s.in_memory) continue;
                local_op(OP_LOCAL_GET, fp_);
                local_op(OP_LOCAL_GET, v->param_index);
                store(v->type, s.index);
            }
        }

        gen_block_items(*f.body);
        if (!is_void(f.ret)) {
            // Дійшли до кінця без return: main повертає 0 (правило C++),
            // для інших функцій це невизначена поведінка — теж даємо 0.
            const_i32(0);
        }
        restore_sp();
        extra_locals = next_local_ - nparams;
        // кінцевий 'end' тіла додає викликач
    }

private:
    struct LoopLabels {
        std::size_t break_depth;
        std::size_t continue_depth;
    };

    // ------------------------------------------------ низький рівень
    void line(const std::string& s) {
        if (!with_text_) return;
        text.append(depth_ * 2 + 2, ' ');
        text += s;
        text += '\n';
    }
    void op(std::uint8_t o) {
        code.push_back(o);
        line(op_text(o));
    }
    void const_i32(std::int32_t v) {
        code.push_back(OP_I32_CONST);
        put_s32(code, v);
        line("i32.const " + std::to_string(v));
    }
    void local_op(std::uint8_t o, std::uint32_t idx) {
        code.push_back(o);
        put_u32(code, idx);
        const char* n = o == OP_LOCAL_GET ? "local.get " : o == OP_LOCAL_SET ? "local.set " : "local.tee ";
        line(n + std::to_string(idx));
    }
    void global_op(std::uint8_t o, std::uint32_t idx) {
        code.push_back(o);
        put_u32(code, idx);
        line(std::string(o == OP_GLOBAL_GET ? "global.get " : "global.set ") + (idx == kGlobalSp ? "$sp" : "$fuel"));
    }
    void mem_op(std::uint8_t o, std::uint32_t align_log2, std::uint32_t offset) {
        code.push_back(o);
        put_u32(code, align_log2);
        put_u32(code, offset);
        const char* n = o == OP_I32_LOAD ? "i32.load" : o == OP_I32_LOAD8_U ? "i32.load8_u"
                      : o == OP_I32_LOAD8_S ? "i32.load8_s" : o == OP_I32_STORE ? "i32.store" : "i32.store8";
        line(std::string(n) + (offset ? " offset=" + std::to_string(offset) : ""));
    }
    void load(const Type* t, std::uint32_t offset = 0) {
        if (is_char(t)) mem_op(OP_I32_LOAD8_S, 0, offset);  // char зі знаком
        else if (storage_size(t) == 1) mem_op(OP_I32_LOAD8_U, 0, offset);
        else mem_op(OP_I32_LOAD, 2, offset);
    }
    void store(const Type* t, std::uint32_t offset = 0) {
        if (storage_size(t) == 1) mem_op(OP_I32_STORE8, 0, offset);
        else mem_op(OP_I32_STORE, 2, offset);
    }
    void call(const FuncDecl* f) {
        code.push_back(OP_CALL);
        put_u32(code, index_.at(f));
        line("call $" + std::string(f->name));
    }
    void open(std::uint8_t o, std::uint8_t blocktype) {
        code.push_back(o);
        code.push_back(blocktype);
        const char* n = o == OP_BLOCK ? "block" : o == OP_LOOP ? "loop" : "if";
        line(std::string(n) + (blocktype == kI32 ? " (result i32)" : ""));
        depth_++;
    }
    void else_() {
        depth_--;
        code.push_back(OP_ELSE);
        line("else");
        depth_++;
    }
    void end() {
        depth_--;
        code.push_back(OP_END);
        line("end");
    }
    void br(std::uint8_t o, std::size_t target) {
        std::uint32_t rel = static_cast<std::uint32_t>(depth_ - 1 - target);
        code.push_back(o);
        put_u32(code, rel);
        line(std::string(o == OP_BR ? "br " : "br_if ") + std::to_string(rel));
    }
    // Умова на стеку: якщо істинна — помилка часу виконання з кодом code.
    void runtime_check(std::int32_t err) {
        open(OP_IF, kEmptyBlock);
        const_i32(err);
        call(runtime_error_);
        end();
    }
    void restore_sp() {
        if (!frame_size) return;
        local_op(OP_LOCAL_GET, fp_);
        const_i32(static_cast<std::int32_t>(frame_size));
        op(OP_I32_ADD);
        global_op(OP_GLOBAL_SET, kGlobalSp);
    }

    std::uint32_t acquire_temp() {
        if (!free_temps_.empty()) {
            std::uint32_t t = free_temps_.back();
            free_temps_.pop_back();
            return t;
        }
        return next_local_++;
    }
    void release_temp(std::uint32_t t) { free_temps_.push_back(t); }

    // ------------------------------------------------ змінні й lvalue
    const Storage& where(const LocalVar* v) {
        auto it = storage_.find(v);
        if (it != storage_.end()) return it->second;
        assert(v->is_global);
        Storage s{true, true, layout_.global_addr.at(v)};
        return storage_.emplace(v, s).first->second;
    }

    // Lvalue, що живе в локалі wasm: повертає її номер.
    bool wasm_local(const Expr* lv, std::uint32_t& idx) {
        if (lv->kind != ExprKind::Var) return false;
        const Storage& s = where(static_cast<const VarRef*>(lv)->var);
        if (s.in_memory) return false;
        idx = s.index;
        return true;
    }

    void var_address(const LocalVar* v) {
        const Storage& s = where(v);
        assert(s.in_memory);
        if (s.global) {
            const_i32(static_cast<std::int32_t>(s.index));
            return;
        }
        local_op(OP_LOCAL_GET, fp_);
        if (s.index) {
            const_i32(static_cast<std::int32_t>(s.index));
            op(OP_I32_ADD);
        }
    }

    // Адреса на стеку -> та сама адреса, або помилка, якщо це nullptr.
    void null_check() {
        std::uint32_t t = acquire_temp();
        local_op(OP_LOCAL_TEE, t);
        op(OP_I32_EQZ);
        runtime_check(kErrNullDeref);
        local_op(OP_LOCAL_GET, t);
        release_temp(t);
    }

    void gen_addr(const Expr* lv) {
        if (lv->kind == ExprKind::Var) {
            var_address(static_cast<const VarRef*>(lv)->var);
        } else {
            assert(lv->kind == ExprKind::Deref);
            auto* d = static_cast<const Deref*>(lv);
            gen(d->pointer);
            if (!d->from_reference) null_check();
        }
    }

    // ------------------------------------------------ вирази

    // Обчислити e і привести до типу target (int чи вказівник -> bool дає 0/1).
    void gen_as(const Expr* e, const Type* target) {
        gen(e);
        if (is_bool(target) && !is_bool(e->type)) {
            const_i32(0);
            op(OP_I32_NE);
        }
        if (is_char(target) && !is_char(e->type)) narrow_char();
    }

    // Значення на стеку -> 8 біт зі знаком, як у char: (v << 24) >> 24.
    void narrow_char() {
        const_i32(24);
        op(OP_I32_SHL);
        const_i32(24);
        op(OP_I32_SHR_S);
    }

    void scale(const Type* pointer_type) {
        std::uint32_t size = size_of(pointer_type->pointee);
        if (size != 1) {
            const_i32(static_cast<std::int32_t>(size));
            op(OP_I32_MUL);
        }
    }

    void gen(const Expr* e) {
        switch (e->kind) {
            case ExprKind::IntLit: const_i32(static_cast<const IntLit*>(e)->value); break;
            case ExprKind::BoolLit: const_i32(static_cast<const BoolLit*>(e)->value ? 1 : 0); break;
            case ExprKind::NullLit: const_i32(0); break;
            case ExprKind::Var: {
                const LocalVar* v = static_cast<const VarRef*>(e)->var;
                const Storage& s = where(v);
                if (!s.in_memory) {
                    local_op(OP_LOCAL_GET, s.index);
                } else if (s.global) {
                    const_i32(static_cast<std::int32_t>(s.index));
                    load(v->type);
                } else {
                    local_op(OP_LOCAL_GET, fp_);
                    load(v->type, s.index);
                }
                break;
            }
            case ExprKind::Unary: {
                auto* u = static_cast<const Unary*>(e);
                if (u->op == Tok::Minus) {
                    const_i32(0);
                    gen(u->operand);
                    op(OP_I32_SUB);
                } else if (u->op == Tok::Tilde) {
                    gen(u->operand);
                    const_i32(-1);
                    op(OP_I32_XOR);
                } else if (u->op == Tok::Not) {
                    gen_as(u->operand, &kBool);
                    op(OP_I32_EQZ);
                } else {
                    gen(u->operand);  // унарний плюс
                }
                break;
            }
            case ExprKind::Binary: {
                auto* b = static_cast<const Binary*>(e);
                gen(b->lhs);
                gen(b->rhs);
                op(arith_op(b->op, unsigned_op(b->op, b->lhs->type, b->rhs->type)));
                break;
            }
            case ExprKind::Logical: {
                auto* l = static_cast<const Logical*>(e);
                gen_as(l->lhs, &kBool);
                open(OP_IF, kI32);
                if (l->op == Tok::AndAnd) {
                    gen_as(l->rhs, &kBool);
                    else_();
                    const_i32(0);
                } else {
                    const_i32(1);
                    else_();
                    gen_as(l->rhs, &kBool);
                }
                end();
                break;
            }
            case ExprKind::Conditional: {
                auto* c = static_cast<const Conditional*>(e);
                gen_as(c->cond, &kBool);
                open(OP_IF, kI32);
                gen_as(c->then_value, c->type);
                else_();
                gen_as(c->else_value, c->type);
                end();
                break;
            }
            case ExprKind::Assign: gen_assign(static_cast<const Assign*>(e)); break;
            case ExprKind::IncDec: gen_incdec(static_cast<const IncDec*>(e)); break;
            case ExprKind::Call: {
                auto* c = static_cast<const Call*>(e);
                for (std::size_t i = 0; i < c->args.size(); ++i) {
                    const Type* pt = c->callee->param_types[i];
                    if (is_ref(pt)) gen(c->args[i]);  // уже адреса
                    else gen_as(c->args[i], pt);
                }
                call(c->callee);
                break;
            }
            case ExprKind::AddrOf: gen_addr(static_cast<const AddrOf*>(e)->operand); break;
            case ExprKind::Deref:
                gen_addr(e);
                load(e->type);
                break;
            case ExprKind::PtrAdd: {
                auto* p = static_cast<const PtrAdd*>(e);
                gen(p->pointer);
                gen(p->offset);
                scale(p->type);
                op(p->subtract ? OP_I32_SUB : OP_I32_ADD);
                break;
            }
            case ExprKind::PtrDiff: {
                auto* p = static_cast<const PtrDiff*>(e);
                gen(p->lhs);
                gen(p->rhs);
                op(OP_I32_SUB);
                std::uint32_t size = size_of(p->lhs->type->pointee);
                if (size != 1) {
                    const_i32(static_cast<std::int32_t>(size));
                    op(OP_I32_DIV_S);
                }
                break;
            }
            case ExprKind::Cast: gen_as(static_cast<const Cast*>(e)->operand, e->type); break;
            case ExprKind::Materialize: {
                auto* m = static_cast<const Materialize*>(e);
                const Storage& s = where(m->temp);
                local_op(OP_LOCAL_GET, fp_);
                gen_as(m->value, m->temp->type);
                store(m->temp->type, s.index);
                var_address(m->temp);
                break;
            }
            case ExprKind::New: gen_new(static_cast<const NewExpr*>(e)); break;
            case ExprKind::FieldAddr: {
                auto* f = static_cast<const FieldAddr*>(e);
                gen(f->base);
                if (f->check_null) null_check();
                if (f->offset) {
                    const_i32(static_cast<std::int32_t>(f->offset));
                    op(OP_I32_ADD);
                }
                break;
            }
            case ExprKind::StructCopy: {
                auto* c = static_cast<const StructCopy*>(e);
                gen_addr(c->target);
                gen_addr(c->source);
                const_i32(static_cast<std::int32_t>(size_of(c->target->type)));
                call(c->copier);
                break;
            }
            case ExprKind::Builtin: {
                auto* b = static_cast<const Builtin*>(e);
                switch (b->which) {
                    case BuiltinKind::MemorySize:
                        code.push_back(OP_MEMORY_SIZE);
                        code.push_back(0);
                        line("memory.size");
                        break;
                    case BuiltinKind::MemoryGrow:
                        gen(b->arg);
                        code.push_back(OP_MEMORY_GROW);
                        code.push_back(0);
                        line("memory.grow");
                        break;
                    case BuiltinKind::HeapBase: const_i32(static_cast<std::int32_t>(layout_.heap_base)); break;
                }
                break;
            }
        }
    }

    // Нове значення для складеного присвоєння: поточне вже на стеку.
    void apply_compound(Tok op_tok, const Type* target, const Expr* value) {
        if (is_pointer(target)) {
            gen(value);
            scale(target);
            op(op_tok == Tok::PlusAssign ? OP_I32_ADD : OP_I32_SUB);
            return;
        }
        gen(value);
        op(arith_op(op_tok, unsigned_op(op_tok, target, value->type)));
        if (is_bool(target)) {
            const_i32(0);
            op(OP_I32_NE);
        }
        if (is_char(target)) narrow_char();
    }

    void gen_assign(const Assign* a) {
        const Type* tt = a->type;
        std::uint32_t idx;
        if (wasm_local(a->target, idx)) {
            if (a->op == Tok::Assign) {
                gen_as(a->value, tt);
            } else {
                local_op(OP_LOCAL_GET, idx);
                apply_compound(a->op, tt, a->value);
            }
            local_op(OP_LOCAL_TEE, idx);
            return;
        }
        gen_addr(a->target);
        if (a->op == Tok::Assign) {
            gen_as(a->value, tt);
        } else {
            std::uint32_t ta = acquire_temp();
            local_op(OP_LOCAL_TEE, ta);
            local_op(OP_LOCAL_GET, ta);
            release_temp(ta);
            load(tt);
            apply_compound(a->op, tt, a->value);
        }
        std::uint32_t tv = acquire_temp();
        local_op(OP_LOCAL_TEE, tv);
        store(tt);
        local_op(OP_LOCAL_GET, tv);
        release_temp(tv);
    }

    void gen_incdec(const IncDec* x) {
        const Type* tt = x->type;
        std::int32_t step = is_pointer(tt) ? static_cast<std::int32_t>(size_of(tt->pointee)) : 1;
        std::uint8_t arith = x->increment ? OP_I32_ADD : OP_I32_SUB;
        std::uint32_t idx;
        if (wasm_local(x->target, idx)) {
            if (!x->prefix) local_op(OP_LOCAL_GET, idx);  // старе значення — результат
            local_op(OP_LOCAL_GET, idx);
            const_i32(step);
            op(arith);
            if (is_char(tt)) narrow_char();
            local_op(x->prefix ? OP_LOCAL_TEE : OP_LOCAL_SET, idx);
            return;
        }
        std::uint32_t ta = acquire_temp(), told = acquire_temp(), tnew = acquire_temp();
        gen_addr(x->target);
        local_op(OP_LOCAL_TEE, ta);
        local_op(OP_LOCAL_GET, ta);
        load(tt);
        local_op(OP_LOCAL_TEE, told);
        const_i32(step);
        op(arith);
        if (is_char(tt)) narrow_char();
        local_op(OP_LOCAL_TEE, tnew);
        store(tt);
        local_op(OP_LOCAL_GET, x->prefix ? tnew : told);
        release_temp(tnew);
        release_temp(told);
        release_temp(ta);
    }

    void gen_new(const NewExpr* n) {
        std::uint32_t elem_size = size_of(n->elem);
        if (n->count) {
            std::uint32_t tbytes = acquire_temp();
            gen(n->count);
            if (elem_size != 1) {
                const_i32(static_cast<std::int32_t>(elem_size));
                op(OP_I32_MUL);
            }
            local_op(OP_LOCAL_TEE, tbytes);
            const_i32(2);  // вид: new[]
            call(n->allocator);
            if (n->zero_fill) {
                std::uint32_t tp = acquire_temp();
                local_op(OP_LOCAL_TEE, tp);
                local_op(OP_LOCAL_GET, tbytes);
                call(n->zero_fill);
                local_op(OP_LOCAL_GET, tp);
                release_temp(tp);
            }
            release_temp(tbytes);
            return;
        }
        const_i32(static_cast<std::int32_t>(elem_size));
        const_i32(1);  // вид: new
        call(n->allocator);
        if (n->zero_fill) {  // new S(): структура в нулях
            std::uint32_t tp = acquire_temp();
            local_op(OP_LOCAL_TEE, tp);
            const_i32(static_cast<std::int32_t>(elem_size));
            call(n->zero_fill);
            local_op(OP_LOCAL_GET, tp);
            release_temp(tp);
        } else if (n->init || n->zero) {
            std::uint32_t tp = acquire_temp();
            local_op(OP_LOCAL_TEE, tp);
            if (n->init) gen_as(n->init, n->elem);
            else const_i32(0);
            store(n->elem);
            local_op(OP_LOCAL_GET, tp);
            release_temp(tp);
        }
    }

    // ------------------------------------------------ інструкції

    void gen_block_items(const Block& b) {
        for (const Stmt* s : b.body) gen_stmt(s);
    }

    // switch: блок для break, усередині — по блоку на кожну мітку, найглибший —
    // для мітки 0. Вибір: порівняння по черзі й br на кінець блоку своєї мітки,
    // а там починаються її інструкції. Наступна мітка йде одразу за ними, тож
    // без break виконання провалюється далі, як у C++.
    void gen_switch(const SwitchStmt* sw) {
        open(OP_BLOCK, kEmptyBlock);
        std::size_t break_depth = depth_ - 1;
        const std::size_t n = sw->cases.size();
        std::vector<std::size_t> label_depth(n);
        for (std::size_t i = n; i-- > 0;) {
            open(OP_BLOCK, kEmptyBlock);
            label_depth[i] = depth_ - 1;
        }
        std::uint32_t t = acquire_temp();
        gen(sw->cond);
        local_op(OP_LOCAL_SET, t);
        std::size_t fallback = break_depth;
        for (std::size_t i = 0; i < n; ++i) {
            const SwitchCase& c = sw->cases[i];
            if (c.is_default) {
                fallback = label_depth[i];
                continue;
            }
            local_op(OP_LOCAL_GET, t);
            const_i32(c.value);
            op(OP_I32_EQ);
            br(OP_BR_IF, label_depth[i]);
        }
        release_temp(t);
        br(OP_BR, fallback);
        loops_.push_back({break_depth, loops_.empty() ? 0 : loops_.back().continue_depth});
        for (std::size_t i = 0; i < n; ++i) {
            end();  // кінець блоку мітки i: далі — її інструкції
            for (const Stmt* s : sw->cases[i].body) gen_stmt(s);
        }
        loops_.pop_back();
        end();
    }

    void gen_loop(const Expr* cond, const Stmt* body, const Expr* step) {
        open(OP_BLOCK, kEmptyBlock);  // вихід (break)
        std::size_t break_depth = depth_ - 1;
        open(OP_LOOP, kEmptyBlock);  // повтор
        std::size_t loop_depth = depth_ - 1;
        if (cond) {
            gen_as(cond, &kBool);
            op(OP_I32_EQZ);
            br(OP_BR_IF, break_depth);
        }
        open(OP_BLOCK, kEmptyBlock);  // continue стрибає в кінець цього блоку
        loops_.push_back({break_depth, depth_ - 1});
        gen_stmt(body);
        loops_.pop_back();
        end();
        if (step) {
            gen(step);
            if (!is_void(step->type)) op(OP_DROP);
        }
        // паливо: кожен оберт циклу коштує одиницю
        global_op(OP_GLOBAL_GET, kGlobalFuel);
        const_i32(1);
        op(OP_I32_SUB);
        code.push_back(OP_GLOBAL_SET);
        put_u32(code, kGlobalFuel);
        line("global.set $fuel");
        global_op(OP_GLOBAL_GET, kGlobalFuel);
        op(OP_I32_EQZ);
        runtime_check(kErrFuel);
        br(OP_BR, loop_depth);
        end();
        end();
    }

    void gen_stmt(const Stmt* s) {
        switch (s->kind) {
            case StmtKind::Block: gen_block_items(*static_cast<const Block*>(s)); break;
            case StmtKind::VarDecl: {
                auto* d = static_cast<const VarDecl*>(s);
                const Storage& st = where(d->var);
                if (is_aggregate(d->var->type)) {
                    // Масив чи структура: спершу нулі (якщо задано не все), потім явні
                    // значення або копія іншої структури.
                    if (d->zero_fill) {
                        var_address(d->var);
                        const_i32(static_cast<std::int32_t>(size_of(d->var->type)));
                        call(d->zero_fill);
                    }
                    for (const InitItem& item : d->items) {
                        local_op(OP_LOCAL_GET, fp_);
                        gen_as(item.value, item.type);
                        store(item.type, st.index + item.offset);
                    }
                    if (d->init) gen(d->init);  // StructCopy, значення не лишає
                    break;
                }
                const Type* vt = is_ref(d->var->type) ? d->var->type : d->var->type;
                if (st.in_memory) local_op(OP_LOCAL_GET, fp_);
                if (!d->init)
                    const_i32(0);  // у C++ тут невизначене значення; ми даємо 0
                else if (is_ref(vt))
                    gen(d->init);  // адреса
                else
                    gen_as(d->init, vt);
                if (st.in_memory) store(vt, st.index);
                else local_op(OP_LOCAL_SET, st.index);
                break;
            }
            case StmtKind::ExprStmt: {
                auto* x = static_cast<const ExprStmt*>(s);
                gen(x->expr);
                if (!is_void(x->expr->type)) op(OP_DROP);
                break;
            }
            case StmtKind::If: {
                auto* i = static_cast<const If*>(s);
                gen_as(i->cond, &kBool);
                open(OP_IF, kEmptyBlock);
                gen_stmt(i->then_branch);
                if (i->else_branch) {
                    else_();
                    gen_stmt(i->else_branch);
                }
                end();
                break;
            }
            case StmtKind::While: {
                auto* w = static_cast<const While*>(s);
                gen_loop(w->cond, w->body, nullptr);
                break;
            }
            case StmtKind::For: {
                auto* f = static_cast<const For*>(s);
                if (f->init) gen_stmt(f->init);
                gen_loop(f->cond, f->body, f->step);
                break;
            }
            case StmtKind::Return: {
                auto* r = static_cast<const Return*>(s);
                if (r->value) gen_as(r->value, ret_);
                restore_sp();
                op(OP_RETURN);
                break;
            }
            case StmtKind::Delete: {
                auto* d = static_cast<const DeleteStmt*>(s);
                gen(d->pointer);
                const_i32(d->array ? 2 : 1);
                call(d->deallocator);
                break;
            }
            case StmtKind::Switch: gen_switch(static_cast<const SwitchStmt*>(s)); break;
            case StmtKind::Break: br(OP_BR, loops_.back().break_depth); break;
            case StmtKind::Continue: br(OP_BR, loops_.back().continue_depth); break;
        }
    }

    const std::unordered_map<const FuncDecl*, std::uint32_t>& index_;
    const MemoryLayout& layout_;
    const FuncDecl* runtime_error_;
    bool with_text_;
    const Type* ret_ = nullptr;
    std::size_t depth_ = 1;  // 1 = тіло функції (неявний блок)
    std::vector<LoopLabels> loops_;
    std::unordered_map<const LocalVar*, Storage> storage_;
    std::uint32_t next_local_ = 0;
    std::uint32_t fp_ = 0;
    std::vector<std::uint32_t> free_temps_;
};

std::string signature_text(const FuncDecl& f, bool with_names) {
    std::string s;
    for (std::size_t i = 0; i < f.param_types.size(); ++i) {
        if (with_names && i < f.params.size() && !f.params[i]->name.empty())
            s += " (param $" + std::string(f.params[i]->name) + " i32)";
        else
            s += " (param i32)";
    }
    if (!is_void(f.ret)) s += " (result i32)";
    return s;
}

MemoryLayout lay_out_memory(const Program& program) {
    MemoryLayout m;
    std::uint32_t addr = kGlobalsStart;
    for (const LocalVar* g : program.globals) {
        addr = align_up(addr, storage_align(g->type));
        m.global_addr[g] = addr;
        addr += storage_size(g->type);
    }
    m.globals_end = (addr + 15) / 16 * 16;
    m.data.assign(m.globals_end - kGlobalsStart, 0);
    auto put = [&](std::uint32_t at, std::uint32_t size, std::int32_t value) {
        auto v = static_cast<std::uint32_t>(value);
        for (std::uint32_t i = 0; i < size; ++i) m.data[at + i] = static_cast<std::uint8_t>(v >> (8 * i));
    };
    for (const LocalVar* g : program.globals) {
        std::uint32_t at = m.global_addr[g] - kGlobalsStart;
        if (is_aggregate(g->type)) {
            for (const InitItem& item : g->global_items) {
                std::int32_t v = item.const_value;
                if (item.addr_var) v += static_cast<std::int32_t>(m.global_addr.at(item.addr_var));
                put(at + item.offset, size_of(item.type), v);
            }
        } else {
            std::int32_t v = g->const_init;
            if (g->init_addr) v += static_cast<std::int32_t>(m.global_addr.at(g->init_addr));
            put(at, storage_size(g->type), v);
        }
    }
    m.stack_limit = m.globals_end;
    m.stack_top = m.globals_end + kStackSize;
    m.heap_base = m.stack_top;
    m.pages = (m.heap_base + 65535) / 65536;
    return m;
}

std::string wat_bytes(const Bytes& b) {
    static const char* hex = "0123456789abcdef";
    std::string s;
    for (std::uint8_t c : b) {
        s += '\\';
        s += hex[c >> 4];
        s += hex[c & 15];
    }
    return s;
}

class WasmBackend final : public Backend {
public:
    explicit WasmBackend(bool with_text) : with_text_(with_text) {}
    const char* name() const override { return "wasm32"; }

    CodegenOutput generate(const Program& program) override {
        // 1. Що досяжне з main (а з new — ще й статистика купи для сторінки).
        CallCollector cc;
        cc.add(program.main);
        bool heap_roots_added = false;
        while (!cc.stack.empty()) {
            const FuncDecl* f = cc.stack.back();
            cc.stack.pop_back();
            if (f->body) cc.stmt(f->body);
            if (!heap_roots_added && f->name == "__kcc_new") {
                heap_roots_added = true;
                for (const FuncDecl* h : program.heap_exports) cc.add(h);
            }
        }

        // 2. Імпорти (без тіла) і визначені функції, у порядку оголошення.
        std::vector<const FuncDecl*> imports{program.runtime_error}, defined, exported;
        for (const FuncDecl* f : program.funcs) {
            if (!cc.seen.count(f) || f == program.runtime_error) continue;
            if (f->body) defined.push_back(f);
            else imports.push_back(f);
        }
        std::unordered_map<const FuncDecl*, std::uint32_t> index;
        std::uint32_t next = 0;
        for (auto* f : imports) index[f] = next++;
        for (auto* f : defined) index[f] = next++;
        if (heap_roots_added)
            for (const FuncDecl* h : program.heap_exports) exported.push_back(h);

        MemoryLayout layout = lay_out_memory(program);

        // 3. Таблиця типів функцій без повторів.
        std::map<std::pair<std::size_t, bool>, std::uint32_t> type_index;
        std::vector<std::pair<std::size_t, bool>> types;
        auto type_of = [&](const FuncDecl* f) {
            auto key = std::make_pair(f->param_types.size(), !is_void(f->ret));
            auto it = type_index.find(key);
            if (it != type_index.end()) return it->second;
            auto idx = static_cast<std::uint32_t>(types.size());
            type_index[key] = idx;
            types.push_back(key);
            return idx;
        };
        for (auto* f : imports) type_of(f);
        for (auto* f : defined) type_of(f);

        CodegenOutput out;
        Bytes& m = out.binary;
        const std::uint8_t header[] = {0x00, 0x61, 0x73, 0x6d, 0x01, 0x00, 0x00, 0x00};
        m.insert(m.end(), std::begin(header), std::end(header));

        Bytes sec;
        // type
        put_u32(sec, static_cast<std::uint32_t>(types.size()));
        for (auto& [nparams, has_result] : types) {
            sec.push_back(0x60);
            put_u32(sec, static_cast<std::uint32_t>(nparams));
            for (std::size_t i = 0; i < nparams; ++i) sec.push_back(kI32);
            put_u32(sec, has_result ? 1 : 0);
            if (has_result) sec.push_back(kI32);
        }
        put_section(m, 1, sec);

        // import
        sec.clear();
        put_u32(sec, static_cast<std::uint32_t>(imports.size()));
        for (auto* f : imports) {
            put_name(sec, "env");
            put_name(sec, f->name);
            sec.push_back(0x00);  // функція
            put_u32(sec, type_of(f));
        }
        put_section(m, 2, sec);

        // function
        sec.clear();
        put_u32(sec, static_cast<std::uint32_t>(defined.size()));
        for (auto* f : defined) put_u32(sec, type_of(f));
        put_section(m, 3, sec);

        // memory: стільки сторінок, щоб влізли глобальні й стек; купа доросте сама
        sec.clear();
        put_u32(sec, 1);
        sec.push_back(0x00);
        put_u32(sec, layout.pages);
        put_section(m, 5, sec);

        // global: $sp і $fuel
        sec.clear();
        put_u32(sec, 2);
        for (std::int32_t init : {static_cast<std::int32_t>(layout.stack_top), kFuel}) {
            sec.push_back(kI32);
            sec.push_back(0x01);  // змінна
            sec.push_back(OP_I32_CONST);
            put_s32(sec, init);
            sec.push_back(OP_END);
        }
        put_section(m, 6, sec);

        // export: main, memory і статистика купи
        sec.clear();
        put_u32(sec, static_cast<std::uint32_t>(2 + exported.size()));
        put_name(sec, "main");
        sec.push_back(0x00);
        put_u32(sec, index.at(program.main));
        put_name(sec, "memory");
        sec.push_back(0x02);
        put_u32(sec, 0);
        for (auto* f : exported) {
            put_name(sec, f->name);
            sec.push_back(0x00);
            put_u32(sec, index.at(f));
        }
        put_section(m, 7, sec);

        // code
        std::string& wat = out.text;
        if (with_text_) {
            wat += ";; згенеровано kcc — компілятором підмножини C++ (курсова, тема 29)\n(module\n";
            for (auto* f : imports)
                wat += "  (import \"env\" \"" + std::string(f->name) + "\" (func $" + std::string(f->name) +
                       signature_text(*f, false) + "))\n";
            wat += "  (memory (export \"memory\") " + std::to_string(layout.pages) + ")\n";
            wat += "  (global $sp (mut i32) (i32.const " + std::to_string(layout.stack_top) + "))  ;; вершина тіньового стека\n";
            wat += "  (global $fuel (mut i32) (i32.const " + std::to_string(kFuel) + "))  ;; паливо для циклів\n";
        }
        sec.clear();
        put_u32(sec, static_cast<std::uint32_t>(defined.size()));
        for (auto* f : defined) {
            FuncEmitter fe(index, layout, program.runtime_error, with_text_);
            fe.emit_function(*f);
            Bytes body;
            if (fe.extra_locals) {
                put_u32(body, 1);
                put_u32(body, fe.extra_locals);
                body.push_back(kI32);
            } else {
                put_u32(body, 0);
            }
            body.insert(body.end(), fe.code.begin(), fe.code.end());
            body.push_back(OP_END);
            put_u32(sec, static_cast<std::uint32_t>(body.size()));
            sec.insert(sec.end(), body.begin(), body.end());

            if (with_text_) {
                wat += "  (func $" + std::string(f->name);
                if (f == program.main) wat += " (export \"main\")";
                if (std::find(exported.begin(), exported.end(), f) != exported.end())
                    wat += " (export \"" + std::string(f->name) + "\")";
                wat += signature_text(*f, true) + "\n";
                if (fe.extra_locals) {
                    wat += "    (local";
                    for (std::uint32_t i = 0; i < fe.extra_locals; ++i) wat += " i32";
                    wat += ")\n";
                }
                wat += fe.text;
                wat += "  )\n";
            }
        }
        put_section(m, 10, sec);

        // data: початкові значення глобальних змінних
        bool any_data = std::any_of(layout.data.begin(), layout.data.end(), [](std::uint8_t b) { return b != 0; });
        if (any_data) {
            sec.clear();
            put_u32(sec, 1);
            sec.push_back(0x00);  // активний сегмент пам'яті 0
            sec.push_back(OP_I32_CONST);
            put_s32(sec, static_cast<std::int32_t>(kGlobalsStart));
            sec.push_back(OP_END);
            put_u32(sec, static_cast<std::uint32_t>(layout.data.size()));
            sec.insert(sec.end(), layout.data.begin(), layout.data.end());
            put_section(m, 11, sec);
            if (with_text_)
                wat += "  (data (i32.const " + std::to_string(kGlobalsStart) + ") \"" + wat_bytes(layout.data) + "\")\n";
        }
        if (with_text_) wat += ")\n";

        // custom "name": імена функцій для налагоджувача й стека помилок
        Bytes names;
        put_u32(names, static_cast<std::uint32_t>(imports.size() + defined.size()));
        for (auto* f : imports) {
            put_u32(names, index.at(f));
            put_name(names, f->name);
        }
        for (auto* f : defined) {
            put_u32(names, index.at(f));
            put_name(names, f->name);
        }
        sec.clear();
        put_name(sec, "name");
        sec.push_back(1);  // підсекція: імена функцій
        put_u32(sec, static_cast<std::uint32_t>(names.size()));
        sec.insert(sec.end(), names.begin(), names.end());
        put_section(m, 0, sec);
        return out;
    }

private:
    bool with_text_;
};

}  // namespace

std::unique_ptr<Backend> make_wasm_backend(bool with_text) { return std::make_unique<WasmBackend>(with_text); }

}  // namespace kcc
