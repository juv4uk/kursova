#include "parser.hpp"

#include <string>

namespace kcc {

namespace {

bool is_assign_op(Tok t) {
    return t == Tok::Assign || t == Tok::PlusAssign || t == Tok::MinusAssign || t == Tok::StarAssign ||
           t == Tok::SlashAssign || t == Tok::PercentAssign;
}

std::string quoted(std::string_view s) { return "'" + std::string(s) + "'"; }

}  // namespace

Parser::Parser(const std::vector<Token>& tokens, ChunkArena& arena) : toks_(tokens), arena_(arena) {}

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

std::uint32_t Parser::new_local() { return current_func_->num_locals++; }

// ---------------------------------------------------------------- верхній рівень

bool Parser::at_type() const {
    Tok k = peek().kind;
    return k == Tok::KwInt || k == Tok::KwBool || k == Tok::KwVoid;
}

const Type* Parser::parse_type() {
    const Token& t = advance();
    switch (t.kind) {
        case Tok::KwInt: break;
        case Tok::KwBool: break;
        case Tok::KwVoid: break;
        default: error_at(t.loc, std::string("очікувався тип, а маємо ") + tok_name(t.kind));
    }
    if (check(Tok::Star)) error_at(peek().loc, "вказівники будуть у наступному кроці");
    if (t.kind == Tok::KwInt) return &kInt;
    if (t.kind == Tok::KwBool) return &kBool;
    return &kVoid;
}

Program Parser::parse_program() {
    std::vector<FuncDecl*> funcs;
    while (!check(Tok::End)) parse_top_level(funcs);

    FuncDecl* main_fn = nullptr;
    for (FuncDecl* f : funcs)
        if (f->name == "main") main_fn = f;
    if (!main_fn || !main_fn->body) error_at(peek().loc, "немає визначення функції main");
    if (main_fn->ret != &kInt || !main_fn->params.empty())
        error_at(main_fn->loc, "main має бути 'int main()'");
    main_fn->used = true;

    Program p;
    p.funcs = arena_.copy_array(funcs);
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
    if (!at_type()) error_at(loc, std::string("очікувалось оголошення функції, а маємо ") + tok_name(peek().kind));
    const Type* ret = parse_type();
    const Token& name = expect(Tok::Ident, "(ім'я функції)");
    if (!check(Tok::LParen)) error_at(peek().loc, "глобальні змінні будуть у наступних кроках");
    advance();

    std::vector<Param> params;
    if (check(Tok::KwVoid) && peek(1).kind == Tok::RParen) advance();  // f(void)
    if (!check(Tok::RParen)) {
        do {
            SrcLoc ploc = peek().loc;
            const Type* pt = parse_type();
            if (pt == &kVoid) error_at(ploc, "параметр не може мати тип void");
            std::string_view pname;
            if (check(Tok::Ident)) pname = advance().text;
            params.push_back(Param{pname, pt});
        } while (match(Tok::Comma));
    }
    expect(Tok::RParen, "після параметрів");

    // Перше оголошення чи повторне?
    FuncDecl* fn = nullptr;
    if (Symbol* prev = syms_.lookup(name.text)) {
        fn = prev->func;
        bool same = fn->ret == ret && fn->params.size() == params.size();
        for (std::size_t i = 0; same && i < params.size(); ++i) same = fn->params[i].type == params[i].type;
        if (!same) error_at(name.loc, "оголошення " + quoted(name.text) + " не збігається з попереднім");
    } else {
        fn = node<FuncDecl>();
        fn->name = name.text;
        fn->ret = ret;
        fn->params = arena_.copy_array(params);
        fn->loc = name.loc;
        fn->extern_c = extern_c;
        syms_.declare_func(name.text, fn);
        funcs.push_back(fn);
    }

    if (match(Tok::Semi)) return;  // лише прототип

    if (fn->body) error_at(name.loc, "функцію " + quoted(name.text) + " вже визначено");
    fn->params = arena_.copy_array(params);  // імена беремо з визначення
    fn->num_locals = 0;
    current_func_ = fn;

    SymbolTable::ScopeGuard scope(syms_);  // параметри і тіло — одна область
    for (const Param& p : fn->params) {
        std::uint32_t idx = new_local();
        if (!p.name.empty() && !syms_.declare_var(p.name, p.type, idx))
            error_at(name.loc, "параметр " + quoted(p.name) + " повторюється");
    }
    if (!check(Tok::LBrace)) error_at(peek().loc, "очікувалось тіло функції або ';'");
    fn->body = parse_block(/*new_scope=*/false);
    current_func_ = nullptr;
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
        case Tok::KwVoid: return parse_var_decl();
        case Tok::KwIf: return parse_if();
        case Tok::KwWhile: return parse_while();
        case Tok::KwFor: return parse_for();
        case Tok::KwReturn: return parse_return();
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

// int a = 1, b;  ->  Block з кількох VarDecl (без нової області видимості)
Stmt* Parser::parse_var_decl() {
    SrcLoc loc = peek().loc;
    const Type* type = parse_type();
    if (type == &kVoid) error_at(loc, "змінна не може мати тип void");
    std::vector<Stmt*> decls;
    do {
        const Token& name = expect(Tok::Ident, "(ім'я змінної)");
        VarDecl* d = node<VarDecl>();
        d->kind = StmtKind::VarDecl;
        d->loc = name.loc;
        d->name = name.text;
        d->type = type;
        d->init = nullptr;
        if (match(Tok::Assign)) {
            d->init = parse_assign();
            require_value(d->init);
        }
        // Ім'я видно одразу після свого декларатора, як у C++.
        d->local = new_local();
        if (!syms_.declare_var(name.text, type, d->local))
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
    require_value(s->cond);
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
    require_value(s->cond);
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
        require_value(s->cond);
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
        s->value = parse_expr();
        if (current_func_->ret == &kVoid) error_at(s->loc, "void-функція не повертає значення");
        require_value(s->value);
    } else if (current_func_->ret != &kVoid) {
        error_at(s->loc, "функція має повернути значення типу " + std::string(current_func_->ret->name));
    }
    expect(Tok::Semi, "після return");
    return s;
}

// ---------------------------------------------------------------- вирази

void Parser::require_value(Expr* e) const {
    if (e->type == &kVoid) error_at(e->loc, "вираз типу void не має значення");
}

VarRef* Parser::as_lvalue(Expr* e, const char* what) {
    if (e->kind != ExprKind::Var) error_at(e->loc, std::string("ліворуч від ") + what + " має бути змінна");
    return static_cast<VarRef*>(e);
}

Expr* Parser::parse_expr() { return parse_assign(); }

Expr* Parser::parse_conditional() {
    Expr* cond = parse_or();
    if (!check(Tok::Question)) return cond;
    SrcLoc loc = advance().loc;
    require_value(cond);
    Expr* a = parse_expr();
    expect(Tok::Colon, "у виразі ?:");
    Expr* b = parse_conditional();
    require_value(a);
    require_value(b);
    Conditional* c = node<Conditional>();
    c->kind = ExprKind::Conditional;
    c->type = (a->type == &kBool && b->type == &kBool) ? &kBool : &kInt;
    c->loc = loc;
    c->cond = cond;
    c->then_value = a;
    c->else_value = b;
    return c;
}

Expr* Parser::parse_assign() {
    Expr* lhs = parse_conditional();
    if (!is_assign_op(peek().kind)) return lhs;
    const Token& op = advance();
    VarRef* target = as_lvalue(lhs, tok_name(op.kind));
    Expr* value = parse_assign();  // правоасоціативне
    require_value(value);
    Assign* a = node<Assign>();
    a->kind = ExprKind::Assign;
    a->type = target->type;
    a->loc = op.loc;
    a->op = op.kind;
    a->target = target;
    a->value = value;
    return a;
}

Expr* Parser::make_binary(Tok op, Expr* l, Expr* r, SrcLoc loc) {
    require_value(l);
    require_value(r);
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
    Binary* e = node<Binary>();
    e->kind = ExprKind::Binary;
    e->loc = loc;
    e->op = op;
    e->lhs = l;
    e->rhs = r;
    bool cmp = op == Tok::Eq || op == Tok::Ne || op == Tok::Lt || op == Tok::Le || op == Tok::Gt || op == Tok::Ge;
    e->type = cmp ? &kBool : &kInt;  // bool в арифметиці стає int, як у C++
    return e;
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
    if (t.kind == Tok::Plus || t.kind == Tok::Minus || t.kind == Tok::Not) {
        advance();
        Expr* operand = parse_unary();
        require_value(operand);
        Unary* u = node<Unary>();
        u->kind = ExprKind::Unary;
        u->loc = t.loc;
        u->op = t.kind;
        u->operand = operand;
        u->type = t.kind == Tok::Not ? &kBool : &kInt;
        return u;
    }
    if (t.kind == Tok::PlusPlus || t.kind == Tok::MinusMinus) {
        advance();
        VarRef* target = as_lvalue(parse_unary(), tok_name(t.kind));
        if (target->type != &kInt) error_at(t.loc, "++/-- лише для int (для bool заборонено з C++17)");
        IncDec* e = node<IncDec>();
        e->kind = ExprKind::IncDec;
        e->type = &kInt;
        e->loc = t.loc;
        e->increment = t.kind == Tok::PlusPlus;
        e->prefix = true;
        e->target = target;
        return e;
    }
    if (t.kind == Tok::Star) error_at(t.loc, "розіменування вказівника буде в наступному кроці");
    return parse_postfix();
}

Expr* Parser::parse_postfix() {
    Expr* e = parse_primary();
    while (check(Tok::PlusPlus) || check(Tok::MinusMinus)) {
        const Token& t = advance();
        VarRef* target = as_lvalue(e, tok_name(t.kind));
        if (target->type != &kInt) error_at(t.loc, "++/-- лише для int (для bool заборонено з C++17)");
        IncDec* x = node<IncDec>();
        x->kind = ExprKind::IncDec;
        x->type = &kInt;
        x->loc = t.loc;
        x->increment = t.kind == Tok::PlusPlus;
        x->prefix = false;
        x->target = target;
        e = x;
    }
    return e;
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
        case Tok::LParen: {
            Expr* e = parse_expr();
            expect(Tok::RParen, "після виразу в дужках");
            return e;
        }
        case Tok::Ident: {
            Symbol* sym = syms_.lookup(t.text);
            if (!sym) error_at(t.loc, quoted(t.text) + " не оголошено");
            if (check(Tok::LParen)) {
                if (sym->kind != SymKind::Func) error_at(t.loc, quoted(t.text) + " не є функцією");
                advance();
                FuncDecl* fn = sym->func;
                std::vector<Expr*> args;
                if (!check(Tok::RParen)) {
                    do {
                        Expr* a = parse_assign();
                        require_value(a);
                        args.push_back(a);
                    } while (match(Tok::Comma));
                }
                expect(Tok::RParen, "після аргументів");
                if (args.size() != fn->params.size())
                    error_at(t.loc, quoted(t.text) + " чекає " + std::to_string(fn->params.size()) +
                                        " аргумент(и), а передано " + std::to_string(args.size()));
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
            VarRef* v = node<VarRef>();
            v->kind = ExprKind::Var;
            v->type = sym->type;
            v->loc = t.loc;
            v->name = t.text;
            v->local = sym->local;
            return v;
        }
        default:
            error_at(t.loc, std::string("очікувався вираз, а маємо ") + tok_name(t.kind));
    }
}

}  // namespace kcc
