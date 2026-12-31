#include "parser.hpp"

#include <string>

namespace kcc {

namespace {

bool is_assign_op(Tok t) {
    return t == Tok::Assign || t == Tok::PlusAssign || t == Tok::MinusAssign || t == Tok::StarAssign ||
           t == Tok::SlashAssign || t == Tok::PercentAssign;
}

bool is_comparison(Tok op) {
    return op == Tok::Eq || op == Tok::Ne || op == Tok::Lt || op == Tok::Le || op == Tok::Gt || op == Tok::Ge;
}

std::string quoted(std::string_view s) { return "'" + std::string(s) + "'"; }
std::string tq(const Type* t) { return "'" + type_name(t) + "'"; }

}  // namespace

Parser::Parser(const std::vector<Token>& tokens, std::size_t user_start, ChunkArena& arena)
    : toks_(tokens), user_start_(user_start), arena_(arena), types_(arena) {}

const Token& Parser::peek(std::size_t ahead) const {
    std::size_t i = pos_ + ahead;
    return i < toks_.size() ? toks_[i] : toks_.back();
}

const Token& Parser::advance() {
    const Token& t = peek();
    if (pos_ < toks_.size() - 1) pos_++;
    return t;
}

bool Parser::match(Tok k) {
    if (!check(k)) return false;
    advance();
    return true;
}

const Token& Parser::expect(Tok k, const char* what) {
    if (!check(k))
        error_at(peek().loc, std::string("очікувалось ") + tok_name(k) + " " + what + ", а маємо " +
                                 tok_name(peek().kind));
    return advance();
}

void Parser::error_at(SrcLoc loc, const std::string& msg) const { fail(loc, msg); }

LocalVar* Parser::new_local(std::string_view name, const Type* type, SrcLoc loc) {
    LocalVar* v = arena_.make<LocalVar>();
    v->name = name;
    v->type = type;
    v->loc = loc;
    current_locals_.push_back(v);
    return v;
}

FuncDecl* Parser::runtime_func(const char* name, SrcLoc loc) {
    Symbol* s = syms_.lookup(name);
    // Рантайм — частина компілятора: якщо функції немає, це помилка kcc, а не програми.
    if (!s || s->kind != SymKind::Func) error_at(loc, std::string("у рантаймі немає ") + name);
    s->func->used = true;
    return s->func;
}

// ---------------------------------------------------------------- типи

bool Parser::at_type() const {
    Tok k = peek().kind;
    return k == Tok::KwInt || k == Tok::KwBool || k == Tok::KwVoid || k == Tok::KwConst;
}

const Type* Parser::parse_base_type() {
    bool c = match(Tok::KwConst);
    const Token& t = advance();
    const Type* base = nullptr;
    switch (t.kind) {
        case Tok::KwInt: base = &kInt; break;
        case Tok::KwBool: base = &kBool; break;
        case Tok::KwVoid: base = &kVoid; break;
        default: error_at(t.loc, std::string("очікувався тип, а маємо ") + tok_name(t.kind));
    }
    if (match(Tok::KwConst)) c = true;  // int const
    return types_.with_const(base, c);
}

const Type* Parser::parse_pointer_suffix(const Type* t) {
    while (check(Tok::Star)) {
        advance();
        if (is_void(types_.unqualified(t))) error_at(peek().loc, "void* не підтримується");
        t = types_.pointer_to(t);
        if (match(Tok::KwConst)) t = types_.with_const(t, true);
    }
    return t;
}

const Type* Parser::parse_type_id() { return parse_pointer_suffix(parse_base_type()); }

const Type* Parser::parse_declarator_type(const Type* base) {
    const Type* t = parse_pointer_suffix(base);
    if (check(Tok::AndAnd)) error_at(peek().loc, "rvalue-посилання (&&) не підтримуються");
    if (match(Tok::Amp)) {
        if (is_void(t)) error_at(peek().loc, "посилання на void не буває");
        t = types_.reference_to(t);
        if (check(Tok::Amp) || check(Tok::Star)) error_at(peek().loc, "посилання на посилання чи вказівник на посилання не буває");
    }
    return t;
}

// ---------------------------------------------------------------- верхній рівень

Program Parser::parse_program() {
    std::vector<FuncDecl*> funcs;
    while (!check(Tok::End)) parse_top_level(funcs);

    Program p;
    for (FuncDecl* f : funcs)
        if (f->name == "main" && !f->runtime) p.main = f;
    if (!p.main || !p.main->body) error_at(peek().loc, "немає визначення функції main");
    if (p.main->ret != &kInt || !p.main->param_types.empty())
        error_at(p.main->loc, "main має бути 'int main()'");
    p.main->used = true;

    std::vector<FuncDecl*> heap_exports;
    for (FuncDecl* f : funcs) {
        if (f->runtime && f->name == "kcc_runtime_error") p.runtime_error = f;
        if (f->runtime && f->name.substr(0, 11) == "__kcc_heap_") heap_exports.push_back(f);
    }
    p.funcs = arena_.copy_array(funcs);
    p.globals = arena_.copy_array(globals_);
    p.heap_exports = arena_.copy_array(heap_exports);
    return p;
}

void Parser::parse_top_level(std::vector<FuncDecl*>& funcs) {
    bool extern_c = false;
    if (match(Tok::KwExtern)) {
        const Token& lang = expect(Tok::StrLit, "після extern");
        if (lang.text != "C") error_at(lang.loc, "підтримується лише extern \"C\"");
        extern_c = true;
    }
    SrcLoc loc = peek().loc;
    if (!at_type()) error_at(loc, std::string("очікувалось оголошення, а маємо ") + tok_name(peek().kind));
    const Type* base = parse_base_type();
    const Type* t = parse_declarator_type(base);
    const Token& name = expect(Tok::Ident, "(ім'я)");
    if (check(Tok::LParen)) {
        parse_function(t, name, extern_c, funcs);
    } else {
        if (extern_c) error_at(loc, "extern \"C\" підтримується лише для функцій");
        parse_globals(base, t, name);
    }
}

void Parser::parse_function(const Type* ret, const Token& name, bool extern_c, std::vector<FuncDecl*>& funcs) {
    if (is_ref(ret)) error_at(name.loc, "повернення посилання ще не підтримується");
    ret = types_.unqualified(ret);
    expect(Tok::LParen, "після імені функції");

    struct ParamInfo {
        const Type* type;
        std::string_view name;
        SrcLoc loc;
    };
    std::vector<ParamInfo> params;
    if (check(Tok::KwVoid) && peek(1).kind == Tok::RParen) advance();  // f(void)
    if (!check(Tok::RParen)) {
        do {
            SrcLoc ploc = peek().loc;
            if (!at_type()) error_at(ploc, "очікувався тип параметра");
            const Type* pt = parse_declarator_type(parse_base_type());
            if (is_void(pt)) error_at(ploc, "параметр не може мати тип void");
            std::string_view pname;
            if (check(Tok::Ident)) pname = advance().text;
            params.push_back(ParamInfo{pt, pname, ploc});
        } while (match(Tok::Comma));
    }
    expect(Tok::RParen, "після параметрів");

    // Сигнатура: const верхнього рівня у параметра на неї не впливає.
    std::vector<const Type*> sig;
    for (auto& p : params) sig.push_back(is_ref(p.type) ? p.type : types_.unqualified(p.type));

    FuncDecl* fn = nullptr;
    if (Symbol* prev = syms_.lookup(name.text)) {
        if (prev->kind != SymKind::Func) error_at(name.loc, quoted(name.text) + " вже оголошено як змінну");
        fn = prev->func;
        bool same = fn->ret == ret && fn->param_types.size() == sig.size();
        for (std::size_t i = 0; same && i < sig.size(); ++i) same = fn->param_types[i] == sig[i];
        if (!same) error_at(name.loc, "оголошення " + quoted(name.text) + " не збігається з попереднім");
    } else {
        fn = node<FuncDecl>();
        fn->name = name.text;
        fn->ret = ret;
        fn->param_types = arena_.copy_array(sig);
        fn->loc = name.loc;
        fn->extern_c = extern_c;
        fn->runtime = pos_ <= user_start_;
        syms_.declare_func(name.text, fn);
        funcs.push_back(fn);
    }

    if (match(Tok::Semi)) return;  // лише прототип

    if (fn->body) error_at(name.loc, "функцію " + quoted(name.text) + " вже визначено");
    current_func_ = fn;
    current_locals_.clear();

    SymbolTable::ScopeGuard scope(syms_);  // параметри і тіло — одна область
    std::vector<LocalVar*> pvars;
    for (std::size_t i = 0; i < params.size(); ++i) {
        LocalVar* v = new_local(params[i].name, params[i].type, params[i].loc);
        v->is_param = true;
        v->param_index = static_cast<std::uint32_t>(i);
        pvars.push_back(v);
        if (!params[i].name.empty() && !syms_.declare_var(params[i].name, v))
            error_at(params[i].loc, "параметр " + quoted(params[i].name) + " повторюється");
    }
    fn->params = arena_.copy_array(pvars);
    if (!check(Tok::LBrace)) error_at(peek().loc, "очікувалось тіло функції або ';'");
    fn->body = parse_block(/*new_scope=*/false);
    fn->locals = arena_.copy_array(current_locals_);
    current_func_ = nullptr;
}

std::optional<std::int32_t> Parser::eval_const(const Expr* e) const {
    switch (e->kind) {
        case ExprKind::IntLit: return static_cast<const IntLit*>(e)->value;
        case ExprKind::BoolLit: return static_cast<const BoolLit*>(e)->value ? 1 : 0;
        case ExprKind::NullLit: return 0;
        case ExprKind::Cast: return eval_const(static_cast<const Cast*>(e)->operand);
        case ExprKind::Unary: {
            auto* u = static_cast<const Unary*>(e);
            auto v = eval_const(u->operand);
            if (!v) return std::nullopt;
            if (u->op == Tok::Minus) return static_cast<std::int32_t>(0u - static_cast<std::uint32_t>(*v));
            if (u->op == Tok::Not) return *v == 0 ? 1 : 0;
            return *v;
        }
        default: return std::nullopt;
    }
}

void Parser::parse_globals(const Type* base, const Type* first_type, const Token& first_name) {
    const Type* t = first_type;
    const Token* name = &first_name;
    for (;;) {
        if (is_void(t)) error_at(name->loc, "змінна не може мати тип void");
        if (is_ref(t)) error_at(name->loc, "глобальні посилання ще не підтримуються");
        LocalVar* v = arena_.make<LocalVar>();
        v->name = name->text;
        v->type = t;
        v->loc = name->loc;
        v->is_global = true;
        v->addressed = true;
        if (match(Tok::Assign)) {
            Expr* init = convert(parse_assign(), types_.unqualified(t), "у початковому значенні");
            auto c = eval_const(init);
            if (!c) error_at(init->loc, "глобальна змінна приймає лише сталий вираз (число, true/false, nullptr)");
            v->const_init = is_bool(t) ? (*c != 0) : *c;
        } else if (t->is_const) {
            error_at(name->loc, "const-змінна " + quoted(name->text) + " має бути ініціалізована");
        }
        if (!syms_.declare_var(name->text, v)) error_at(name->loc, quoted(name->text) + " вже оголошено");
        globals_.push_back(v);
        if (!match(Tok::Comma)) break;
        t = parse_declarator_type(base);
        name = &expect(Tok::Ident, "(ім'я змінної)");
    }
    expect(Tok::Semi, "після оголошення");
}

// ---------------------------------------------------------------- інструкції

Block* Parser::parse_block(bool new_scope) {
    SrcLoc loc = expect(Tok::LBrace, "на початку блоку").loc;
    std::vector<Stmt*> body;
    auto parse_body = [&] {
        while (!check(Tok::RBrace)) {
            if (check(Tok::End)) error_at(loc, "незакритий блок '{'");
            body.push_back(parse_stmt());
        }
    };
    if (new_scope) {
        SymbolTable::ScopeGuard scope(syms_);
        parse_body();
    } else {
        parse_body();
    }
    advance();  // '}'
    Block* b = node<Block>();
    b->kind = StmtKind::Block;
    b->loc = loc;
    b->body = arena_.copy_array(body);
    return b;
}

Stmt* Parser::parse_stmt() {
    SrcLoc loc = peek().loc;
    switch (peek().kind) {
        case Tok::LBrace: return parse_block(true);
        case Tok::KwInt:
        case Tok::KwBool:
        case Tok::KwVoid:
        case Tok::KwConst: return parse_var_decl();
        case Tok::KwIf: return parse_if();
        case Tok::KwWhile: return parse_while();
        case Tok::KwFor: return parse_for();
        case Tok::KwReturn: return parse_return();
        case Tok::KwDelete: return parse_delete();
        case Tok::KwBreak:
        case Tok::KwContinue: {
            bool brk = advance().kind == Tok::KwBreak;
            if (loop_depth_ == 0) error_at(loc, brk ? "'break' поза циклом" : "'continue' поза циклом");
            expect(Tok::Semi, brk ? "після break" : "після continue");
            Stmt* s = node<Stmt>();
            s->kind = brk ? StmtKind::Break : StmtKind::Continue;
            s->loc = loc;
            return s;
        }
        case Tok::Semi: {
            advance();
            Block* empty = node<Block>();
            empty->kind = StmtKind::Block;
            empty->loc = loc;
            return empty;
        }
        default: {
            ExprStmt* s = node<ExprStmt>();
            s->kind = StmtKind::ExprStmt;
            s->loc = loc;
            s->expr = parse_expr();
            expect(Tok::Semi, "після виразу");
            return s;
        }
    }
}

// int a = 1, *p = &a, &r = a;  ->  Block з кількох VarDecl (без нової області)
Stmt* Parser::parse_var_decl() {
    SrcLoc loc = peek().loc;
    const Type* base = parse_base_type();
    std::vector<Stmt*> decls;
    do {
        const Type* type = parse_declarator_type(base);
        const Token& name = expect(Tok::Ident, "(ім'я змінної)");
        if (is_void(type)) error_at(name.loc, "змінна не може мати тип void");
        VarDecl* d = node<VarDecl>();
        d->kind = StmtKind::VarDecl;
        d->loc = name.loc;
        d->init = nullptr;
        if (match(Tok::Assign)) {
            Expr* init = parse_assign();
            require_value(init);
            d->init = is_ref(type) ? bind_reference(init, type, "в ініціалізації посилання")
                                   : convert(init, types_.unqualified(type), "в ініціалізації");
        } else if (is_ref(type)) {
            error_at(name.loc, "посилання " + quoted(name.text) + " має бути ініціалізоване");
        } else if (type->is_const) {
            error_at(name.loc, "const-змінна " + quoted(name.text) + " має бути ініціалізована");
        }
        // Ім'я видно одразу після свого декларатора, як у C++.
        d->var = new_local(name.text, type, name.loc);
        if (!syms_.declare_var(name.text, d->var))
            error_at(name.loc, quoted(name.text) + " вже оголошено в цій області");
        decls.push_back(d);
    } while (match(Tok::Comma));
    expect(Tok::Semi, "після оголошення");
    if (decls.size() == 1) return decls[0];
    Block* b = node<Block>();
    b->kind = StmtKind::Block;
    b->loc = loc;
    b->body = arena_.copy_array(decls);
    return b;
}

Stmt* Parser::parse_if() {
    If* s = node<If>();
    s->kind = StmtKind::If;
    s->loc = advance().loc;
    expect(Tok::LParen, "після if");
    s->cond = parse_expr();
    require_scalar(s->cond, "в умові if");
    expect(Tok::RParen, "після умови");
    {
        SymbolTable::ScopeGuard scope(syms_);
        s->then_branch = parse_stmt();
    }
    s->else_branch = nullptr;
    if (match(Tok::KwElse)) {
        SymbolTable::ScopeGuard scope(syms_);
        s->else_branch = parse_stmt();
    }
    return s;
}

Stmt* Parser::parse_while() {
    While* s = node<While>();
    s->kind = StmtKind::While;
    s->loc = advance().loc;
    expect(Tok::LParen, "після while");
    s->cond = parse_expr();
    require_scalar(s->cond, "в умові while");
    expect(Tok::RParen, "після умови");
    SymbolTable::ScopeGuard scope(syms_);
    loop_depth_++;
    s->body = parse_stmt();
    loop_depth_--;
    return s;
}

Stmt* Parser::parse_for() {
    For* s = node<For>();
    s->kind = StmtKind::For;
    s->loc = advance().loc;
    expect(Tok::LParen, "після for");
    SymbolTable::ScopeGuard scope(syms_);  // змінна з init видна лише в циклі
    s->init = nullptr;
    if (at_type()) {
        s->init = parse_var_decl();  // сама з'їдає ';'
    } else if (!match(Tok::Semi)) {
        ExprStmt* e = node<ExprStmt>();
        e->kind = StmtKind::ExprStmt;
        e->loc = peek().loc;
        e->expr = parse_expr();
        expect(Tok::Semi, "після ініціалізації for");
        s->init = e;
    }
    s->cond = nullptr;
    if (!check(Tok::Semi)) {
        s->cond = parse_expr();
        require_scalar(s->cond, "в умові for");
    }
    expect(Tok::Semi, "після умови for");
    s->step = check(Tok::RParen) ? nullptr : parse_expr();
    expect(Tok::RParen, "після заголовка for");
    SymbolTable::ScopeGuard body_scope(syms_);
    loop_depth_++;
    s->body = parse_stmt();
    loop_depth_--;
    return s;
}

Stmt* Parser::parse_return() {
    Return* s = node<Return>();
    s->kind = StmtKind::Return;
    s->loc = advance().loc;
    s->value = nullptr;
    if (!check(Tok::Semi)) {
        Expr* v = parse_expr();
        if (is_void(current_func_->ret)) error_at(s->loc, "void-функція не повертає значення");
        require_value(v);
        s->value = convert(v, current_func_->ret, "у return");
    } else if (!is_void(current_func_->ret)) {
        error_at(s->loc, "функція має повернути значення типу " + type_name(current_func_->ret));
    }
    expect(Tok::Semi, "після return");
    return s;
}

Stmt* Parser::parse_delete() {
    DeleteStmt* s = node<DeleteStmt>();
    s->kind = StmtKind::Delete;
    s->loc = advance().loc;
    s->array = false;
    if (match(Tok::LBracket)) {
        expect(Tok::RBracket, "у delete[]");
        s->array = true;
    }
    s->pointer = parse_unary();
    if (!is_pointer(s->pointer->type)) error_at(s->loc, "delete чекає вказівник, а маємо " + tq(s->pointer->type));
    expect(Tok::Semi, "після delete");
    s->deallocator = runtime_func("__kcc_delete", s->loc);
    return s;
}

// ---------------------------------------------------------------- типізація

bool Parser::is_lvalue(const Expr* e) const {
    if (e->kind == ExprKind::Deref) return true;
    if (e->kind == ExprKind::Var) return !is_ref(static_cast<const VarRef*>(e)->var->type);
    return false;
}

void Parser::require_lvalue(const Expr* e, const char* what) const {
    if (!is_lvalue(e)) error_at(e->loc, std::string(what) + " потребує змінної або *вказівника (lvalue)");
}

void Parser::require_modifiable(const Expr* e, const char* what) const {
    require_lvalue(e, what);
    if (e->type->is_const) error_at(e->loc, std::string(what) + ": не можна змінювати " + tq(e->type));
}

void Parser::require_value(const Expr* e) const {
    if (is_void(e->type)) error_at(e->loc, "вираз типу void не має значення");
}

void Parser::require_scalar(const Expr* e, const char* where) const {
    require_value(e);
    (void)where;
}

Expr* Parser::make_cast(Expr* e, const Type* to) {
    if (e->type == to) return e;
    Cast* c = node<Cast>();
    c->kind = ExprKind::Cast;
    c->type = to;
    c->loc = e->loc;
    c->operand = e;
    return c;
}

// Неявне перетворення для ініціалізації, присвоєння, аргументу, return.
Expr* Parser::convert(Expr* e, const Type* to, const char* where) {
    require_value(e);
    const Type* from = types_.unqualified(e->type);
    to = types_.unqualified(to);
    auto bad = [&]() -> Expr* {
        error_at(e->loc, std::string("не можна перетворити ") + tq(e->type) + " на " + tq(to) + " " + where);
    };
    if (from == to) return e;
    if (is_bool(to)) {
        if (is_arith(from) || is_pointer(from) || is_nullptr(from)) return e;  // codegen дасть 0/1
        return bad();
    }
    if (is_int(to)) {
        if (is_arith(from)) return e;
        return bad();
    }
    if (is_pointer(to)) {
        if (is_nullptr(from)) return make_cast(e, to);
        if (is_pointer(from)) {
            // T* -> const T*: можна додати const до того, на що вказуємо, але не зняти.
            const Type* fp = from->pointee;
            const Type* tp = to->pointee;
            if (types_.unqualified(fp) == types_.unqualified(tp) && (!fp->is_const || tp->is_const))
                return make_cast(e, to);
        }
        if (is_int(from) && e->kind == ExprKind::IntLit && static_cast<IntLit*>(e)->value == 0)
            error_at(e->loc, "для нульового вказівника пиши nullptr");
        return bad();
    }
    return bad();
}

Expr* Parser::make_addr_of(Expr* lvalue, SrcLoc loc) {
    if (lvalue->kind == ExprKind::Deref) {
        auto* d = static_cast<Deref*>(lvalue);
        if (!d->from_reference) return d->pointer;  // &*p == p
    }
    if (lvalue->kind == ExprKind::Var) static_cast<VarRef*>(lvalue)->var->addressed = true;
    AddrOf* a = node<AddrOf>();
    a->kind = ExprKind::AddrOf;
    a->type = types_.pointer_to(lvalue->type);
    a->loc = loc;
    a->operand = lvalue;
    return a;
}

// Посилання зберігається як адреса. Ініціалізатор — lvalue того самого типу,
// або для const T& будь-яке значення, з якого компілятор робить тимчасовий об'єкт.
Expr* Parser::bind_reference(Expr* e, const Type* ref_type, const char* where) {
    const Type* referent = ref_type->pointee;
    bool same_type = types_.unqualified(e->type) == types_.unqualified(referent);
    if (is_lvalue(e) && same_type) {
        if (e->type->is_const && !referent->is_const)
            error_at(e->loc, std::string("посилання ") + tq(ref_type) + " не можна прив'язати до " + tq(e->type) +
                                 " " + where);
        return make_addr_of(e, e->loc);
    }
    if (!referent->is_const) {
        if (!same_type)
            error_at(e->loc, std::string("посилання ") + tq(ref_type) + " не можна прив'язати до значення типу " +
                                 tq(e->type) + " " + where);
        error_at(e->loc, std::string("неконстантне посилання ") + tq(ref_type) +
                             " не можна прив'язати до тимчасового значення " + where);
    }
    // const T& до rvalue: тимчасова змінна в кадрі живе до кінця функції.
    LocalVar* temp = new_local("", types_.unqualified(referent), e->loc);
    temp->addressed = true;
    Materialize* m = node<Materialize>();
    m->kind = ExprKind::Materialize;
    m->type = types_.pointer_to(referent);
    m->loc = e->loc;
    m->temp = temp;
    m->value = convert(e, temp->type, where);
    return m;
}

Expr* Parser::make_var_ref(LocalVar* v, SrcLoc loc) {
    VarRef* r = node<VarRef>();
    r->kind = ExprKind::Var;
    r->loc = loc;
    r->var = v;
    if (is_ref(v->type)) {
        // Змінна-посилання — це адреса; вживання імені неявно розіменовує її.
        r->type = types_.pointer_to(v->type->pointee);
        return make_deref(r, loc, /*from_reference=*/true);
    }
    r->type = v->type;
    return r;
}

Expr* Parser::make_deref(Expr* ptr, SrcLoc loc, bool from_reference) {
    if (is_nullptr(ptr->type)) error_at(loc, "nullptr розіменовувати не можна");
    if (!is_pointer(ptr->type)) error_at(loc, "розіменування потребує вказівника, а маємо " + tq(ptr->type));
    Deref* d = node<Deref>();
    d->kind = ExprKind::Deref;
    d->type = ptr->type->pointee;
    d->loc = loc;
    d->pointer = ptr;
    d->from_reference = from_reference;
    return d;
}

Expr* Parser::make_binary(Tok op, Expr* l, Expr* r, SrcLoc loc) {
    require_value(l);
    require_value(r);
    const Type* lt = types_.unqualified(l->type);
    const Type* rt = types_.unqualified(r->type);
    auto bad = [&]() -> Expr* {
        error_at(loc, std::string("оператор ") + tok_name(op) + " не застосовний до " + tq(l->type) + " і " +
                          tq(r->type));
    };

    if (op == Tok::AndAnd || op == Tok::OrOr) {
        Logical* e = node<Logical>();
        e->kind = ExprKind::Logical;
        e->type = &kBool;
        e->loc = loc;
        e->op = op;
        e->lhs = l;
        e->rhs = r;
        return e;
    }

    bool lp = is_pointer(lt), rp = is_pointer(rt);
    if (lp || rp || is_nullptr(lt) || is_nullptr(rt)) {
        if ((op == Tok::Plus || op == Tok::Minus) && lp && is_arith(rt)) {
            PtrAdd* e = node<PtrAdd>();
            e->kind = ExprKind::PtrAdd;
            e->type = lt;
            e->loc = loc;
            e->pointer = l;
            e->offset = r;
            e->subtract = op == Tok::Minus;
            return e;
        }
        if (op == Tok::Plus && is_arith(lt) && rp) {
            PtrAdd* e = node<PtrAdd>();
            e->kind = ExprKind::PtrAdd;
            e->type = rt;
            e->loc = loc;
            e->pointer = r;
            e->offset = l;
            e->subtract = false;
            return e;
        }
        if (op == Tok::Minus && lp && rp) {
            if (types_.unqualified(lt->pointee) != types_.unqualified(rt->pointee)) return bad();
            PtrDiff* e = node<PtrDiff>();
            e->kind = ExprKind::PtrDiff;
            e->type = &kInt;
            e->loc = loc;
            e->lhs = l;
            e->rhs = r;
            return e;
        }
        if (is_comparison(op)) {
            bool ok = false;
            if (lp && rp) ok = types_.unqualified(lt->pointee) == types_.unqualified(rt->pointee);
            else if ((op == Tok::Eq || op == Tok::Ne) && ((lp || is_nullptr(lt)) && (rp || is_nullptr(rt)))) ok = true;
            if (!ok) return bad();
            Binary* e = node<Binary>();
            e->kind = ExprKind::Binary;
            e->type = &kBool;
            e->loc = loc;
            e->op = op;
            e->lhs = l;
            e->rhs = r;
            return e;
        }
        return bad();
    }

    if (!is_arith(lt) || !is_arith(rt)) return bad();
    Binary* e = node<Binary>();
    e->kind = ExprKind::Binary;
    e->loc = loc;
    e->op = op;
    e->lhs = l;
    e->rhs = r;
    e->type = is_comparison(op) ? &kBool : &kInt;  // bool в арифметиці стає int, як у C++
    return e;
}

// ---------------------------------------------------------------- вирази

Expr* Parser::parse_expr() { return parse_assign(); }

Expr* Parser::parse_assign() {
    Expr* lhs = parse_conditional();
    if (!is_assign_op(peek().kind)) return lhs;
    const Token& op = advance();
    require_modifiable(lhs, tok_name(op.kind));
    Expr* value = parse_assign();  // правоасоціативне
    require_value(value);
    const Type* tt = types_.unqualified(lhs->type);
    if (op.kind == Tok::Assign) {
        value = convert(value, tt, "у присвоєнні");
    } else if (is_pointer(tt)) {
        if ((op.kind != Tok::PlusAssign && op.kind != Tok::MinusAssign) || !is_arith(value->type))
            error_at(op.loc, std::string("для вказівника є лише += і -= з цілим, а не ") + tok_name(op.kind));
    } else if (!is_arith(tt) || !is_arith(value->type)) {
        error_at(op.loc, std::string("оператор ") + tok_name(op.kind) + " не застосовний до " + tq(lhs->type) +
                             " і " + tq(value->type));
    }
    Assign* a = node<Assign>();
    a->kind = ExprKind::Assign;
    a->type = tt;
    a->loc = op.loc;
    a->op = op.kind;
    a->target = lhs;
    a->value = value;
    return a;
}

Expr* Parser::parse_conditional() {
    Expr* cond = parse_or();
    if (!check(Tok::Question)) return cond;
    SrcLoc loc = advance().loc;
    require_scalar(cond, "в умові ?:");
    Expr* a = parse_expr();
    expect(Tok::Colon, "у виразі ?:");
    Expr* b = parse_conditional();
    require_value(a);
    require_value(b);
    const Type* at = types_.unqualified(a->type);
    const Type* bt = types_.unqualified(b->type);
    const Type* type = nullptr;
    if (is_arith(at) && is_arith(bt)) {
        type = (is_bool(at) && is_bool(bt)) ? &kBool : &kInt;
    } else if (is_pointer(at) && is_pointer(bt) && types_.unqualified(at->pointee) == types_.unqualified(bt->pointee)) {
        bool c = at->pointee->is_const || bt->pointee->is_const;
        type = types_.pointer_to(types_.with_const(at->pointee, c));
    } else if (is_pointer(at) && is_nullptr(bt)) {
        type = at;
    } else if (is_nullptr(at) && is_pointer(bt)) {
        type = bt;
    } else if (is_nullptr(at) && is_nullptr(bt)) {
        type = &kNullptr;
    } else {
        error_at(loc, "гілки ?: мають несумісні типи " + tq(a->type) + " і " + tq(b->type));
    }
    Conditional* c = node<Conditional>();
    c->kind = ExprKind::Conditional;
    c->type = type;
    c->loc = loc;
    c->cond = cond;
    c->then_value = is_pointer(type) ? convert(a, type, "у ?:") : a;
    c->else_value = is_pointer(type) ? convert(b, type, "у ?:") : b;
    return c;
}

Expr* Parser::parse_or() {
    Expr* e = parse_and();
    while (check(Tok::OrOr)) {
        SrcLoc loc = advance().loc;
        e = make_binary(Tok::OrOr, e, parse_and(), loc);
    }
    return e;
}

Expr* Parser::parse_and() {
    Expr* e = parse_equality();
    while (check(Tok::AndAnd)) {
        SrcLoc loc = advance().loc;
        e = make_binary(Tok::AndAnd, e, parse_equality(), loc);
    }
    return e;
}

Expr* Parser::parse_equality() {
    Expr* e = parse_relational();
    while (check(Tok::Eq) || check(Tok::Ne)) {
        const Token& op = advance();
        e = make_binary(op.kind, e, parse_relational(), op.loc);
    }
    return e;
}

Expr* Parser::parse_relational() {
    Expr* e = parse_additive();
    while (check(Tok::Lt) || check(Tok::Le) || check(Tok::Gt) || check(Tok::Ge)) {
        const Token& op = advance();
        e = make_binary(op.kind, e, parse_additive(), op.loc);
    }
    return e;
}

Expr* Parser::parse_additive() {
    Expr* e = parse_multiplicative();
    while (check(Tok::Plus) || check(Tok::Minus)) {
        const Token& op = advance();
        e = make_binary(op.kind, e, parse_multiplicative(), op.loc);
    }
    return e;
}

Expr* Parser::parse_multiplicative() {
    Expr* e = parse_unary();
    while (check(Tok::Star) || check(Tok::Slash) || check(Tok::Percent)) {
        const Token& op = advance();
        e = make_binary(op.kind, e, parse_unary(), op.loc);
    }
    return e;
}

Expr* Parser::parse_unary() {
    const Token& t = peek();
    switch (t.kind) {
        case Tok::Plus:
        case Tok::Minus:
        case Tok::Not: {
            advance();
            Expr* operand = parse_unary();
            require_value(operand);
            const Type* ot = types_.unqualified(operand->type);
            if (t.kind != Tok::Not && !is_arith(ot))
                error_at(t.loc, std::string("унарний ") + tok_name(t.kind) + " не застосовний до " + tq(operand->type));
            Unary* u = node<Unary>();
            u->kind = ExprKind::Unary;
            u->loc = t.loc;
            u->op = t.kind;
            u->operand = operand;
            u->type = t.kind == Tok::Not ? &kBool : &kInt;
            return u;
        }
        case Tok::PlusPlus:
        case Tok::MinusMinus: {
            advance();
            Expr* target = parse_unary();
            require_modifiable(target, tok_name(t.kind));
            const Type* tt = types_.unqualified(target->type);
            if (!is_int(tt) && !is_pointer(tt)) error_at(t.loc, "++/-- лише для int і вказівників (для bool заборонено з C++17)");
            IncDec* e = node<IncDec>();
            e->kind = ExprKind::IncDec;
            e->type = tt;
            e->loc = t.loc;
            e->increment = t.kind == Tok::PlusPlus;
            e->prefix = true;
            e->target = target;
            return e;
        }
        case Tok::Star: {
            advance();
            Expr* ptr = parse_unary();
            return make_deref(ptr, t.loc);
        }
        case Tok::Amp: {
            advance();
            Expr* operand = parse_unary();
            require_lvalue(operand, "взяття адреси &");
            return make_addr_of(operand, t.loc);
        }
        case Tok::KwNew: advance(); return parse_new(t.loc);
        case Tok::KwSizeof: {
            advance();
            expect(Tok::LParen, "після sizeof");
            if (!at_type()) error_at(peek().loc, "sizeof поки приймає лише тип: sizeof(int*)");
            const Type* ty = parse_declarator_type(parse_base_type());
            expect(Tok::RParen, "після типу в sizeof");
            if (is_ref(ty)) ty = ty->pointee;
            if (is_void(ty)) error_at(t.loc, "sizeof(void) не буває");
            IntLit* e = node<IntLit>();
            e->kind = ExprKind::IntLit;
            e->type = &kInt;
            e->loc = t.loc;
            e->value = static_cast<std::int32_t>(size_of(ty));
            return e;
        }
        default: return parse_postfix();
    }
}

Expr* Parser::parse_new(SrcLoc loc) {
    if (!at_type()) error_at(peek().loc, "після new очікувався тип");
    const Type* elem = parse_type_id();
    if (is_void(elem)) error_at(loc, "new void не буває");
    NewExpr* n = node<NewExpr>();
    n->kind = ExprKind::New;
    n->loc = loc;
    n->elem = elem;
    n->type = types_.pointer_to(elem);
    n->count = nullptr;
    n->init = nullptr;
    n->zero = false;
    if (match(Tok::LBracket)) {
        n->count = convert(parse_expr(), &kInt, "у розмірі масиву");
        expect(Tok::RBracket, "після розміру масиву");
        if (match(Tok::LParen)) {
            expect(Tok::RParen, "new T[n]() приймає лише порожні дужки");
            n->zero = true;
        }
    } else if (match(Tok::LParen)) {
        if (check(Tok::RParen)) {
            n->zero = true;
        } else {
            n->init = convert(parse_assign(), types_.unqualified(elem), "у new");
        }
        expect(Tok::RParen, "після ініціалізатора new");
    }
    if (elem->is_const && !n->init && !n->zero) error_at(loc, "new const-об'єкта потребує ініціалізатора");
    n->allocator = runtime_func("__kcc_new", loc);
    n->zero_fill = n->zero && n->count ? runtime_func("__kcc_zero", loc) : nullptr;
    return n;
}

Expr* Parser::parse_postfix() {
    Expr* e = parse_primary();
    for (;;) {
        if (check(Tok::LBracket)) {
            SrcLoc loc = advance().loc;
            Expr* index = parse_expr();
            expect(Tok::RBracket, "після індексу");
            require_value(e);
            if (!is_pointer(e->type)) error_at(loc, "індексувати можна лише вказівник, а маємо " + tq(e->type));
            if (!is_arith(index->type)) error_at(loc, "індекс має бути цілим, а маємо " + tq(index->type));
            e = make_deref(make_binary(Tok::Plus, e, index, loc), loc);  // p[i] == *(p + i)
        } else if (check(Tok::PlusPlus) || check(Tok::MinusMinus)) {
            const Token& t = advance();
            require_modifiable(e, tok_name(t.kind));
            const Type* tt = types_.unqualified(e->type);
            if (!is_int(tt) && !is_pointer(tt)) error_at(t.loc, "++/-- лише для int і вказівників (для bool заборонено з C++17)");
            IncDec* x = node<IncDec>();
            x->kind = ExprKind::IncDec;
            x->type = tt;
            x->loc = t.loc;
            x->increment = t.kind == Tok::PlusPlus;
            x->prefix = false;
            x->target = e;
            e = x;
        } else {
            return e;
        }
    }
}

Expr* Parser::parse_builtin(const Token& name) {
    Builtin* b = node<Builtin>();
    b->kind = ExprKind::Builtin;
    b->loc = name.loc;
    b->type = &kInt;
    b->arg = nullptr;
    expect(Tok::LParen, "після вбудованої функції");
    if (name.text == "__builtin_memory_size") {
        b->which = BuiltinKind::MemorySize;
    } else if (name.text == "__builtin_heap_base") {
        b->which = BuiltinKind::HeapBase;
    } else if (name.text == "__builtin_memory_grow") {
        b->which = BuiltinKind::MemoryGrow;
        b->arg = convert(parse_assign(), &kInt, "у __builtin_memory_grow");
    } else {
        error_at(name.loc, "невідома вбудована функція " + quoted(name.text));
    }
    expect(Tok::RParen, "після аргументів");
    return b;
}

Expr* Parser::parse_primary() {
    const Token& t = advance();
    switch (t.kind) {
        case Tok::IntLit: {
            if (t.value > 2147483647LL) error_at(t.loc, "число не влазить в int");
            IntLit* e = node<IntLit>();
            e->kind = ExprKind::IntLit;
            e->type = &kInt;
            e->loc = t.loc;
            e->value = static_cast<std::int32_t>(t.value);
            return e;
        }
        case Tok::KwTrue:
        case Tok::KwFalse: {
            BoolLit* e = node<BoolLit>();
            e->kind = ExprKind::BoolLit;
            e->type = &kBool;
            e->loc = t.loc;
            e->value = t.kind == Tok::KwTrue;
            return e;
        }
        case Tok::KwNullptr: {
            Expr* e = node<Expr>();
            e->kind = ExprKind::NullLit;
            e->type = &kNullptr;
            e->loc = t.loc;
            return e;
        }
        case Tok::KwReinterpretCast: {
            expect(Tok::Lt, "після reinterpret_cast");
            const Type* to = types_.unqualified(parse_type_id());
            expect(Tok::Gt, "після типу в reinterpret_cast");
            expect(Tok::LParen, "після reinterpret_cast<...>");
            Expr* v = parse_expr();
            expect(Tok::RParen, "після виразу в reinterpret_cast");
            require_value(v);
            const Type* from = types_.unqualified(v->type);
            bool ok = (is_pointer(to) && (is_pointer(from) || is_int(from))) || (is_int(to) && is_pointer(from));
            if (!ok) error_at(t.loc, "reinterpret_cast з " + tq(v->type) + " на " + tq(to) + " не підтримується");
            Cast* c = node<Cast>();
            c->kind = ExprKind::Cast;
            c->type = to;
            c->loc = t.loc;
            c->operand = v;
            return c;
        }
        case Tok::LParen: {
            Expr* e = parse_expr();
            expect(Tok::RParen, "після виразу в дужках");
            return e;
        }
        case Tok::Ident: {
            if (t.text.substr(0, 10) == "__builtin_") return parse_builtin(t);
            Symbol* sym = syms_.lookup(t.text);
            if (!sym) error_at(t.loc, quoted(t.text) + " не оголошено");
            if (check(Tok::LParen)) {
                if (sym->kind != SymKind::Func) error_at(t.loc, quoted(t.text) + " не є функцією");
                advance();
                FuncDecl* fn = sym->func;
                std::vector<Expr*> args;
                if (!check(Tok::RParen)) {
                    do {
                        args.push_back(parse_assign());
                    } while (match(Tok::Comma));
                }
                expect(Tok::RParen, "після аргументів");
                if (args.size() != fn->param_types.size())
                    error_at(t.loc, quoted(t.text) + " чекає " + std::to_string(fn->param_types.size()) +
                                        " аргумент(и), а передано " + std::to_string(args.size()));
                for (std::size_t i = 0; i < args.size(); ++i) {
                    const Type* pt = fn->param_types[i];
                    args[i] = is_ref(pt) ? bind_reference(args[i], pt, "в аргументі")
                                         : convert(args[i], pt, "в аргументі");
                }
                fn->used = true;
                Call* c = node<Call>();
                c->kind = ExprKind::Call;
                c->type = fn->ret;
                c->loc = t.loc;
                c->callee = fn;
                c->args = arena_.copy_array(args);
                return c;
            }
            if (sym->kind != SymKind::Var) error_at(t.loc, "функцію " + quoted(t.text) + " треба викликати");
            return make_var_ref(sym->var, t.loc);
        }
        default:
            error_at(t.loc, std::string("очікувався вираз, а маємо ") + tok_name(t.kind));
    }
}

}  // namespace kcc
