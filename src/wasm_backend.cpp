// Генерація WebAssembly (MVP, лише i32).
//
// int і bool обидва лягають в i32 (bool — 0 або 1). Локальні змінні — це
// локали wasm-функції: параметри мають номери 0..n-1, далі решта змінних.
// Функції, які лише оголошено, стають імпортами з модуля "env" (їх дає JS).
// Модуль також оголошує пам'ять на одну сторінку й експортує її як "memory":
// вона знадобиться для купи, коли з'являться new/delete.
#include <cassert>
#include <map>
#include <string>
#include <unordered_map>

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
    OP_I32_CONST = 0x41,
    OP_I32_EQZ = 0x45,
    OP_I32_EQ = 0x46,
    OP_I32_NE = 0x47,
    OP_I32_LT_S = 0x48,
    OP_I32_GT_S = 0x4a,
    OP_I32_LE_S = 0x4c,
    OP_I32_GE_S = 0x4e,
    OP_I32_ADD = 0x6a,
    OP_I32_SUB = 0x6b,
    OP_I32_MUL = 0x6c,
    OP_I32_DIV_S = 0x6d,
    OP_I32_REM_S = 0x6f,
};
constexpr std::uint8_t kI32 = 0x7f;
constexpr std::uint8_t kEmptyBlock = 0x40;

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
        bool sign = byte & 0x40;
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

const char* binop_text(std::uint8_t op) {
    switch (op) {
        case OP_I32_EQ: return "i32.eq";
        case OP_I32_NE: return "i32.ne";
        case OP_I32_LT_S: return "i32.lt_s";
        case OP_I32_GT_S: return "i32.gt_s";
        case OP_I32_LE_S: return "i32.le_s";
        case OP_I32_GE_S: return "i32.ge_s";
        case OP_I32_ADD: return "i32.add";
        case OP_I32_SUB: return "i32.sub";
        case OP_I32_MUL: return "i32.mul";
        case OP_I32_DIV_S: return "i32.div_s";
        case OP_I32_REM_S: return "i32.rem_s";
        case OP_I32_EQZ: return "i32.eqz";
        case OP_DROP: return "drop";
        case OP_RETURN: return "return";
        case OP_UNREACHABLE: return "unreachable";
    }
    return "?";
}

std::uint8_t arith_op(Tok t) {
    switch (t) {
        case Tok::Plus: case Tok::PlusAssign: return OP_I32_ADD;
        case Tok::Minus: case Tok::MinusAssign: return OP_I32_SUB;
        case Tok::Star: case Tok::StarAssign: return OP_I32_MUL;
        case Tok::Slash: case Tok::SlashAssign: return OP_I32_DIV_S;
        case Tok::Percent: case Tok::PercentAssign: return OP_I32_REM_S;
        case Tok::Eq: return OP_I32_EQ;
        case Tok::Ne: return OP_I32_NE;
        case Tok::Lt: return OP_I32_LT_S;
        case Tok::Le: return OP_I32_LE_S;
        case Tok::Gt: return OP_I32_GT_S;
        case Tok::Ge: return OP_I32_GE_S;
        default: assert(false); return OP_UNREACHABLE;
    }
}

// Генерує тіло однієї функції: байти + (за бажанням) рядки WAT.
class FuncEmitter {
public:
    FuncEmitter(const std::unordered_map<const FuncDecl*, std::uint32_t>& index, bool with_text)
        : index_(index), with_text_(with_text) {}

    Bytes code;
    std::string text;

    void emit_function(const FuncDecl& f) {
        ret_ = f.ret;
        depth_ = 1;
        gen_block_items(*f.body);
        if (f.ret != &kVoid) {
            // Дійшли до кінця без return: main повертає 0 (правило C++),
            // для інших функцій це невизначена поведінка — теж даємо 0.
            const_i32(0);
        }
        // кінцевий 'end' тіла додає викликач
    }

private:
    struct LoopLabels {
        std::size_t break_depth;     // глибина блоку, що виходить з циклу
        std::size_t continue_depth;  // глибина блоку, що веде на крок/умову
    };

    void line(const std::string& s) {
        if (!with_text_) return;
        text.append(depth_ * 2 + 2, ' ');
        text += s;
        text += '\n';
    }

    void op(std::uint8_t o) {
        code.push_back(o);
        line(binop_text(o));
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
    // Перехід на мітку, відкриту на глибині target (рахуємо від тіла функції).
    void br(std::uint8_t o, std::size_t target) {
        std::uint32_t rel = static_cast<std::uint32_t>(depth_ - 1 - target);
        code.push_back(o);
        put_u32(code, rel);
        line(std::string(o == OP_BR ? "br " : "br_if ") + std::to_string(rel));
    }

    // ---------------- вирази

    // Обчислити e і привести до типу target (int -> bool дає 0/1).
    void gen_as(const Expr* e, const Type* target) {
        gen(e);
        if (target == &kBool && e->type == &kInt) {
            const_i32(0);
            op(OP_I32_NE);
        }
    }

    void gen(const Expr* e) {
        switch (e->kind) {
            case ExprKind::IntLit: const_i32(static_cast<const IntLit*>(e)->value); break;
            case ExprKind::BoolLit: const_i32(static_cast<const BoolLit*>(e)->value ? 1 : 0); break;
            case ExprKind::Var: local_op(OP_LOCAL_GET, static_cast<const VarRef*>(e)->local); break;
            case ExprKind::Unary: {
                auto* u = static_cast<const Unary*>(e);
                if (u->op == Tok::Minus) {
                    const_i32(0);
                    gen(u->operand);
                    op(OP_I32_SUB);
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
                op(arith_op(b->op));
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
            case ExprKind::Assign: {
                auto* a = static_cast<const Assign*>(e);
                if (a->op == Tok::Assign) {
                    gen_as(a->value, a->target->type);
                } else {
                    local_op(OP_LOCAL_GET, a->target->local);
                    gen(a->value);
                    op(arith_op(a->op));
                    if (a->target->type == &kBool) {
                        const_i32(0);
                        op(OP_I32_NE);
                    }
                }
                local_op(OP_LOCAL_TEE, a->target->local);
                break;
            }
            case ExprKind::IncDec: {
                auto* x = static_cast<const IncDec*>(e);
                std::uint32_t idx = x->target->local;
                if (!x->prefix) local_op(OP_LOCAL_GET, idx);  // старе значення — результат
                local_op(OP_LOCAL_GET, idx);
                const_i32(1);
                op(x->increment ? OP_I32_ADD : OP_I32_SUB);
                local_op(x->prefix ? OP_LOCAL_TEE : OP_LOCAL_SET, idx);
                break;
            }
            case ExprKind::Call: {
                auto* c = static_cast<const Call*>(e);
                for (std::size_t i = 0; i < c->args.size(); ++i) gen_as(c->args[i], c->callee->params[i].type);
                call(c->callee);
                break;
            }
        }
    }

    // ---------------- інструкції

    void gen_block_items(const Block& b) {
        for (const Stmt* s : b.body) gen_stmt(s);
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
            if (step->type != &kVoid) op(OP_DROP);
        }
        br(OP_BR, loop_depth);
        end();
        end();
    }

    void gen_stmt(const Stmt* s) {
        switch (s->kind) {
            case StmtKind::Block: gen_block_items(*static_cast<const Block*>(s)); break;
            case StmtKind::VarDecl: {
                auto* d = static_cast<const VarDecl*>(s);
                if (d->init)
                    gen_as(d->init, d->type);
                else
                    const_i32(0);  // у C++ тут невизначене значення; ми даємо 0
                local_op(OP_LOCAL_SET, d->local);
                break;
            }
            case StmtKind::ExprStmt: {
                auto* x = static_cast<const ExprStmt*>(s);
                gen(x->expr);
                if (x->expr->type != &kVoid) op(OP_DROP);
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
                op(OP_RETURN);
                break;
            }
            case StmtKind::Break: br(OP_BR, loops_.back().break_depth); break;
            case StmtKind::Continue: br(OP_BR, loops_.back().continue_depth); break;
        }
    }

    const std::unordered_map<const FuncDecl*, std::uint32_t>& index_;
    bool with_text_;
    const Type* ret_ = nullptr;
    std::size_t depth_ = 1;  // 1 = тіло функції (неявний блок)
    std::vector<LoopLabels> loops_;
};

std::string signature_text(const FuncDecl& f, bool with_names) {
    std::string s;
    for (std::size_t i = 0; i < f.params.size(); ++i) {
        if (with_names && !f.params[i].name.empty())
            s += " (param $" + std::string(f.params[i].name) + " i32)";
        else
            s += " (param i32)";
    }
    if (f.ret != &kVoid) s += " (result i32)";
    return s;
}

class WasmBackend final : public Backend {
public:
    explicit WasmBackend(bool with_text) : with_text_(with_text) {}
    const char* name() const override { return "wasm32"; }

    CodegenOutput generate(const Program& program) override {
        // 1. Розкласти функції: імпорти (без тіла, але викликані) і визначені.
        std::vector<const FuncDecl*> imports, defined;
        for (const FuncDecl* f : program.funcs) {
            if (f->body)
                defined.push_back(f);
            else if (f->used)
                imports.push_back(f);
        }
        std::unordered_map<const FuncDecl*, std::uint32_t> index;
        std::uint32_t next = 0;
        for (auto* f : imports) index[f] = next++;
        for (auto* f : defined) index[f] = next++;

        // 2. Таблиця типів функцій без повторів.
        std::map<std::pair<std::size_t, bool>, std::uint32_t> type_index;
        std::vector<std::pair<std::size_t, bool>> types;
        auto type_of = [&](const FuncDecl* f) {
            auto key = std::make_pair(f->params.size(), f->ret != &kVoid);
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
        if (!imports.empty()) {
            sec.clear();
            put_u32(sec, static_cast<std::uint32_t>(imports.size()));
            for (auto* f : imports) {
                put_name(sec, "env");
                put_name(sec, f->name);
                sec.push_back(0x00);  // функція
                put_u32(sec, type_of(f));
            }
            put_section(m, 2, sec);
        }

        // function
        sec.clear();
        put_u32(sec, static_cast<std::uint32_t>(defined.size()));
        for (auto* f : defined) put_u32(sec, type_of(f));
        put_section(m, 3, sec);

        // memory: одна сторінка (64 КіБ), без верхньої межі
        sec.clear();
        put_u32(sec, 1);
        sec.push_back(0x00);
        put_u32(sec, 1);
        put_section(m, 5, sec);

        // export: main і memory
        const FuncDecl* main_fn = nullptr;
        for (auto* f : defined)
            if (f->name == "main") main_fn = f;
        sec.clear();
        put_u32(sec, 2);
        put_name(sec, "main");
        sec.push_back(0x00);
        put_u32(sec, index.at(main_fn));
        put_name(sec, "memory");
        sec.push_back(0x02);
        put_u32(sec, 0);
        put_section(m, 7, sec);

        // code
        std::string& wat = out.text;
        if (with_text_) {
            wat += ";; згенеровано kcc — компілятором підмножини C++ (курсова, тема 29)\n(module\n";
            for (auto* f : imports)
                wat += "  (import \"env\" \"" + std::string(f->name) + "\" (func $" + std::string(f->name) +
                       signature_text(*f, false) + "))\n";
            wat += "  (memory (export \"memory\") 1)\n";
        }
        sec.clear();
        put_u32(sec, static_cast<std::uint32_t>(defined.size()));
        for (auto* f : defined) {
            FuncEmitter fe(index, with_text_);
            fe.emit_function(*f);
            Bytes body;
            std::uint32_t extra = f->num_locals - static_cast<std::uint32_t>(f->params.size());
            if (extra) {
                put_u32(body, 1);
                put_u32(body, extra);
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
                if (f == main_fn) wat += " (export \"main\")";
                wat += signature_text(*f, true) + "\n";
                if (extra) {
                    wat += "    (local";
                    for (std::uint32_t i = 0; i < extra; ++i) wat += " i32";
                    wat += ")\n";
                }
                wat += fe.text;
                wat += "  )\n";
            }
        }
        put_section(m, 10, sec);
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
