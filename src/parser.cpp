#include "parser.hpp"

#include <climits>
#include <string>

namespace kcc {

namespace {

bool is_assign_op(Tok t) {
    return t == Tok::Assign || t == Tok::PlusAssign || t == Tok::MinusAssign || t == Tok::StarAssign ||
           t == Tok::SlashAssign || t == Tok::PercentAssign || t == Tok::AmpAssign || t == Tok::PipeAssign ||
           t == Tok::CaretAssign || t == Tok::ShlAssign || t == Tok::ShrAssign;
}

bool is_shift(Tok op) { return op == Tok::Shl || op == Tok::Shr; }

bool is_comparison(Tok op) {
    return op == Tok::Eq || op == Tok::Ne || op == Tok::Lt || op == Tok::Le || op == Tok::Gt || op == Tok::Ge;
}

std::string quoted(std::string_view s) { return "'" + std::string(s) + "'"; }
std::string tq(const Type* t) { return "'" + type_name(t) + "'"; }

bool is_type_keyword(Tok k) {
    return k == Tok::KwInt || k == Tok::KwBool || k == Tok::KwChar || k == Tok::KwVoid || k == Tok::KwConst ||
           k == Tok::KwUnsigned;
}

// Значення, як його бачить змінна типу t: bool — 0/1, char — 8 біт зі знаком.
std::int32_t narrow(const Type* t, std::int32_t v) {
    if (is_bool(t)) return v != 0;
    if (is_char(t)) return static_cast<std::int8_t>(static_cast<std::uint8_t>(v & 0xff));
    return v;
}

// Найбільший масив, який компілятор погодиться розкласти.
constexpr std::uint64_t kMaxArrayBytes = 16u * 1024 * 1024;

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

bool Parser::is_type_start(std::size_t ahead) const {
    const Token& t = peek(ahead);
    if (is_type_keyword(t.kind) || t.kind == Tok::KwStruct || t.kind == Tok::KwEnum) return true;
    return t.kind == Tok::Ident && (structs_.count(t.text) != 0 || enums_.count(t.text) != 0);
}

// Скільки скалярних значень у типі: для int[2][3] — 6, для struct {int a; bool b[2];} — 3.
static std::uint32_t scalar_count(const Type* t) {
    if (is_array(t)) return t->count * scalar_count(t->pointee);
    if (is_struct(t)) {
        std::uint32_t n = 0;
        for (const Field& f : t->record->fields) n += scalar_count(f.type);
        return n;
    }
    return 1;
}

StructInfo* Parser::struct_named(std::string_view name) {
    auto it = structs_.find(name);
    if (it != structs_.end()) return it->second;
    StructInfo* info = arena_.make<StructInfo>();
    info->name = name;
    structs_.emplace(name, info);
    return info;
}

void Parser::require_complete(const Type* t, SrcLoc loc) const {
    const Type* b = array_base(t);
    if (is_struct(b) && !b->record->complete)
        error_at(loc, "структуру " + quoted(b->record->name) + " ще не визначено: на неї можна лише вказувати");
}

void Parser::check_not_struct_name(std::string_view name, SrcLoc loc) const {
    if (structs_.count(name)) error_at(loc, quoted(name) + " вже оголошено як структуру");
    if (enums_.count(name)) error_at(loc, quoted(name) + " вже оголошено як enum");
}

// enum Kind { END, IDENT, NUMBER = 10, STRING };  Кожне значення — стала типу Kind
// (у виразі стає int). Без імені — просто іменовані сталі int, як у C.
void Parser::parse_enum() {
    advance();  // enum
    if (check(Tok::KwStruct)) error_at(peek().loc, "enum class не підтримується: у kcc лише звичайний enum");
    std::string_view name;
    const Type* type = &kInt;
    EnumInfo* info = nullptr;
    if (check(Tok::Ident)) {
        const Token& n = advance();
        if (n.text == "class" || n.text == "struct")
            error_at(n.loc, "enum class не підтримується: у kcc лише звичайний enum");
        name = n.text;
        check_not_struct_name(name, n.loc);
        if (syms_.lookup(name)) error_at(n.loc, quoted(name) + " вже оголошено");
        info = arena_.make<EnumInfo>();
        info->name = name;
        type = types_.enum_type(info);
    }
    expect(Tok::LBrace, "після імені enum");
    std::int64_t next = 0;
    while (!check(Tok::RBrace)) {
        const Token& en = expect(Tok::Ident, "(ім'я значення enum)");
        check_not_struct_name(en.text, en.loc);
        if (en.text == name) error_at(en.loc, quoted(en.text) + " вже оголошено як enum");
        if (match(Tok::Assign)) {
            Expr* e = parse_conditional();
            auto c = eval_const(e);
            if (!c) error_at(e->loc, "значення enum має бути сталим цілим виразом");
            next = *c;
        }
        if (next > INT_MAX) error_at(en.loc, "значення enum не влазить в int");
        LocalVar* v = arena_.make<LocalVar>();
        v->name = en.text;
        v->type = type;
        v->loc = en.loc;
        v->is_enumerator = true;
        v->has_const_value = true;
        v->const_value = static_cast<std::int32_t>(next);
        if (!syms_.declare_var(en.text, v)) error_at(en.loc, quoted(en.text) + " вже оголошено");
        ++next;
        if (!match(Tok::Comma)) break;
    }
    expect(Tok::RBrace, "в кінці enum");
    expect(Tok::Semi, "після enum");
    if (info) enums_.emplace(name, info);
}

// struct S { int a; S* next; bool flags[4]; };
// Поля кладуться по черзі з вирівнюванням; розмір структури кратний її вирівнюванню.
void Parser::parse_struct() {
    SrcLoc loc = advance().loc;  // struct
    const Token& name = expect(Tok::Ident, "після struct");
    if (Symbol* s = syms_.lookup(name.text); s)
        error_at(name.loc, quoted(name.text) + " вже оголошено як " + (s->kind == SymKind::Func ? "функцію" : "змінну"));
    StructInfo* info = struct_named(name.text);
    if (match(Tok::Semi)) return;  // лише оголошення
    if (info->complete) error_at(name.loc, "структуру " + quoted(name.text) + " вже визначено");
    expect(Tok::LBrace, "після імені структури");
    std::vector<Field> fields;
    std::uint32_t offset = 0, align = 1;
    while (!check(Tok::RBrace)) {
        if (check(Tok::End)) error_at(loc, "незакрита структура '{'");
        if (!at_type()) error_at(peek().loc, std::string("очікувалось поле структури, а маємо ") + tok_name(peek().kind));
        const Type* base = parse_base_type();
        do {
            const Type* ft = parse_declarator_type(base);
            const Token& fname = expect(Tok::Ident, "(ім'я поля)");
            if (check(Tok::LBracket)) {
                std::vector<std::uint32_t> dims;
                if (parse_array_dims(dims)) error_at(fname.loc, "у поля-масиву розмір має бути заданий");
                if (is_ref(ft) || is_void(ft)) error_at(fname.loc, "масиву з елементами " + tq(ft) + " не буває");
                ft = apply_dims(ft, dims, 0, fname.loc);
            }
            if (is_void(ft)) error_at(fname.loc, "поле не може мати тип void");
            if (is_ref(ft)) error_at(fname.loc, "поля-посилання не підтримуються: бери вказівник");
            if (array_base(ft)->is_const) error_at(fname.loc, "const-поля не підтримуються");
            if (array_base(ft)->record == info) error_at(fname.loc, "структура не може містити саму себе: бери вказівник " + quoted(std::string(name.text) + "*"));
            require_complete(ft, fname.loc);
            if (check(Tok::Assign) || check(Tok::LBrace)) error_at(peek().loc, "початкові значення полів не підтримуються");
            for (const Field& f : fields)
                if (f.name == fname.text) error_at(fname.loc, "поле " + quoted(fname.text) + " повторюється");
            std::uint32_t a = align_of(ft);
            offset = (offset + a - 1) / a * a;
            fields.push_back(Field{fname.text, ft, offset});
            if (static_cast<std::uint64_t>(offset) + size_of(ft) > kMaxArrayBytes) error_at(fname.loc, "структура завелика (понад 16 МіБ)");
            offset += size_of(ft);
            if (a > align) align = a;
        } while (match(Tok::Comma));
        expect(Tok::Semi, "після поля");
    }
    advance();  // '}'
    expect(Tok::Semi, "після визначення структури");
    info->fields = arena_.copy_array(fields);
    info->align = align;
    info->size = offset == 0 ? 1 : (offset + align - 1) / align * align;  // порожня структура займає 1 байт, як у C++
    info->complete = true;
}

const Type* Parser::parse_base_type() {
    bool c = match(Tok::KwConst);
    const Token& t = advance();
    const Type* base = nullptr;
    switch (t.kind) {
        case Tok::KwInt: base = &kInt; break;
        case Tok::KwBool: base = &kBool; break;
        case Tok::KwChar: base = &kChar; break;
        case Tok::KwVoid: base = &kVoid; break;
        case Tok::KwUnsigned:  // unsigned або unsigned int
            if (check(Tok::KwChar)) error_at(peek().loc, "unsigned char не підтримується: є char і unsigned");
            match(Tok::KwInt);
            base = &kUInt;
            break;
        case Tok::KwStruct: {  // struct S: якщо S ще не бачили, це оголошення неповної структури
            const Token& n = expect(Tok::Ident, "після struct");
            if (syms_.lookup(n.text)) error_at(n.loc, quoted(n.text) + " — не структура");
            base = types_.struct_type(struct_named(n.text));
            break;
        }
        case Tok::KwEnum: {
            const Token& n = expect(Tok::Ident, "після enum");
            if (!enums_.count(n.text)) error_at(n.loc, "enum " + quoted(n.text) + " не оголошено");
            base = types_.enum_type(enums_.at(n.text));
            break;
        }
        case Tok::Ident:
            if (structs_.count(t.text)) {
                base = types_.struct_type(structs_.at(t.text));
                break;
            }
            if (enums_.count(t.text)) {
                base = types_.enum_type(enums_.at(t.text));
                break;
            }
            [[fallthrough]];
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

// ---------------------------------------------------------------- масиви

bool Parser::parse_array_dims(std::vector<std::uint32_t>& dims) {
    bool unsized = false;
    while (check(Tok::LBracket)) {
        SrcLoc loc = advance().loc;
        if (check(Tok::RBracket)) {
            if (!dims.empty()) error_at(loc, "розмір можна пропустити лише в першому вимірі: a[][3]");
            advance();
            unsized = true;
            dims.push_back(0);
            continue;
        }
        Expr* e = parse_conditional();
        require_value(e);
        if (!is_arith(types_.unqualified(e->type))) error_at(e->loc, "розмір масиву має бути цілим, а маємо " + tq(e->type));
        auto c = eval_const(e);
        if (!c) error_at(e->loc, "розмір масиву має бути сталим виразом: число або const int");
        if (*c <= 0) error_at(e->loc, "розмір масиву має бути додатним, а маємо " + std::to_string(*c));
        dims.push_back(static_cast<std::uint32_t>(*c));
        expect(Tok::RBracket, "після розміру масиву");
    }
    return unsized;
}

// int a[2][3]: dims = {2, 3}; тип будуємо зсередини: int -> int[3] -> int[2][3].
const Type* Parser::apply_dims(const Type* elem, const std::vector<std::uint32_t>& dims, std::size_t from, SrcLoc loc) {
    const Type* t = elem;
    for (std::size_t i = dims.size(); i-- > from;) {
        if (static_cast<std::uint64_t>(dims[i]) * size_of(t) > kMaxArrayBytes) error_at(loc, "масив завеликий (понад 16 МіБ)");
        t = types_.array_of(t, dims[i]);
    }
    return t;
}

const Type* Parser::parse_array_var(const Type* elem, const Token& name, std::vector<InitItem>& items, bool global) {
    std::vector<std::uint32_t> dims;
    bool unsized = parse_array_dims(dims);
    if (is_ref(elem)) error_at(name.loc, "масиву посилань не буває");
    if (is_void(elem)) error_at(name.loc, "масиву void не буває");
    bool has_init = false;
    std::uint32_t n = 0;
    // char s[] = "abc"; char s[8] = {"abc"}; — байти рядка й нуль у кінці
    if (is_char(types_.unqualified(elem)) && dims.size() == 1) {
        bool eq = check(Tok::Assign);
        std::size_t at = eq ? 1 : 0;
        bool braced = peek(at).kind == Tok::LBrace && peek(at + 1).kind == Tok::StrLit;
        if (peek(at).kind == Tok::StrLit || braced) {
            SrcLoc sloc = peek(at + (braced ? 1 : 0)).loc;
            if (eq) advance();
            if (braced) advance();
            std::string s = read_string_literal();
            if (braced) expect(Tok::RBrace, "після рядка");
            n = static_cast<std::uint32_t>(s.size() + 1);
            if (!unsized && n > dims[0])
                error_at(sloc, "рядок (" + std::to_string(n) + " Б з нулем у кінці) не влазить у масив на " +
                                   std::to_string(dims[0]));
            for (std::size_t i = 0; i < s.size(); ++i) {
                if (!s[i]) continue;
                IntLit* lit = node<IntLit>();
                lit->kind = ExprKind::IntLit;
                lit->type = &kChar;
                lit->loc = sloc;
                lit->value = narrow(&kChar, s[i]);
                items.push_back(InitItem{static_cast<std::uint32_t>(i), &kChar, lit, lit->value});
            }
            if (unsized) dims[0] = n;
            const Type* t = apply_dims(elem, dims, 0, name.loc);
            return t;
        }
    }
    if (match(Tok::Assign) && !check(Tok::LBrace))
        error_at(peek().loc, "масив ініціалізується списком {...}; скопіювати масив присвоєнням не можна");
    if (match(Tok::LBrace)) {
        has_init = true;
        const Type* row = apply_dims(elem, dims, 1, name.loc);
        require_complete(row, name.loc);
        n = parse_init_list(types_.array_of(row, unsized ? 0 : dims[0]), 0, items, global, /*braced=*/true);
    }
    if (unsized) {
        if (!has_init) error_at(name.loc, "розмір масиву " + quoted(name.text) + " не задано: напиши [N] або дай список {...}");
        if (n == 0) error_at(name.loc, "масиву нульового розміру не буває");
        dims[0] = n;
    }
    if (elem->is_const && !has_init) error_at(name.loc, "const-масив " + quoted(name.text) + " має бути ініціалізований");
    const Type* t = apply_dims(elem, dims, 0, name.loc);
    require_complete(t, name.loc);
    return t;
}

void Parser::parse_struct_init(const Type* t, const Token& name, std::vector<InitItem>& items, bool global,
                               Expr** copy_src) {
    require_complete(t, name.loc);
    bool has_init = false;
    if (match(Tok::Assign) && !check(Tok::LBrace)) {
        Expr* src = parse_assign();
        if (global) error_at(src->loc, "глобальна структура ініціалізується лише списком сталих {...}");
        if (types_.unqualified(src->type) != types_.unqualified(t) || !is_lvalue(src))
            error_at(src->loc, "структуру " + tq(t) + " ініціалізують списком {...} або іншою змінною того самого типу, а маємо " +
                                   tq(src->type));
        *copy_src = src;
        return;
    }
    if (match(Tok::LBrace)) {
        has_init = true;
        parse_init_list(t, 0, items, global, /*braced=*/true);
    }
    if (t->is_const && !has_init) error_at(name.loc, "const-структура " + quoted(name.text) + " має бути ініціалізована");
}

// Елементи масиву чи поля структури по черзі. Вкладені масиви й структури можна
// писати з дужками {{1, 2}, {3, 4}} або без них {1, 2, 3, 4}, як у C++.
// braced: ми вже з'їли '{' і маємо дійти до '}'. Повертає, скільки членів задано.
std::uint32_t Parser::parse_init_list(const Type* agg, std::uint32_t base, std::vector<InitItem>& items, bool global,
                                      bool braced) {
    const bool unlimited = is_array(agg) && agg->count == 0;
    const std::uint32_t count = is_array(agg) ? agg->count : static_cast<std::uint32_t>(agg->record->fields.size());
    auto member = [&](std::uint32_t i, std::uint32_t& offset) -> const Type* {
        if (is_array(agg)) {
            offset = base + i * size_of(agg->pointee);
            return agg->pointee;
        }
        const Field& f = agg->record->fields[i];
        offset = base + f.offset;
        return types_.with_const(f.type, agg->is_const || array_base(f.type)->is_const);
    };
    auto add = [&](const Type* elem, std::uint32_t offset) {
        Expr* v = parse_assign();
        require_value(v);
        const Type* et = types_.unqualified(elem);
        v = convert(v, et, is_array(agg) ? "в ініціалізаторі масиву" : "в ініціалізаторі структури");
        InitItem item{offset, et, v, 0};
        if (global) {
            auto c = eval_const(v);
            if (!c && !(is_pointer(et) && const_address(v, item.addr_var)))
                error_at(v->loc, "глобальний масив приймає лише сталі значення (числа, true/false, nullptr, \"рядки\")");
            if (c) item.const_value = narrow(et, *c);
        }
        items.push_back(item);
    };
    std::uint32_t i = 0;
    for (;;) {
        if (check(Tok::RBrace)) break;
        if (!unlimited && i >= count)
            error_at(peek().loc, is_array(agg) ? "забагато ініціалізаторів: у масиві " + std::to_string(count) + " елемент(и)"
                                               : "забагато ініціалізаторів: у структурі " + tq(agg) + " " +
                                                     std::to_string(count) + " пол(я)");
        std::uint32_t offset = 0;
        const Type* elem = member(i, offset);
        if (is_aggregate(elem)) {
            bool inner = match(Tok::LBrace);
            parse_init_list(elem, offset, items, global, inner);
        } else if (match(Tok::LBrace)) {  // {5} або {} для одного елемента
            if (!check(Tok::RBrace)) add(elem, offset);
            expect(Tok::RBrace, "після значення елемента");
        } else {
            add(elem, offset);
        }
        ++i;
        if (!braced && !unlimited && i == count) break;  // вкладений член без дужок заповнено; кома — зовнішньому
        if (!match(Tok::Comma)) break;
    }
    if (braced) expect(Tok::RBrace, "в кінці списку ініціалізації");
    return i;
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
    if (!extern_c && check(Tok::KwStruct) && peek(1).kind == Tok::Ident &&
        (peek(2).kind == Tok::LBrace || peek(2).kind == Tok::Semi)) {
        parse_struct();
        return;
    }
    if (!extern_c && check(Tok::KwEnum) &&
        (peek(1).kind == Tok::LBrace || (peek(1).kind == Tok::Ident && peek(2).kind == Tok::LBrace) ||
         (peek(1).kind == Tok::Ident && peek(1).text == "class") || peek(1).kind == Tok::KwStruct)) {
        parse_enum();
        return;
    }
    if (!at_type()) error_at(loc, std::string("очікувалось оголошення, а маємо ") + tok_name(peek().kind));
    const Type* base = parse_base_type();
    const Type* t = parse_declarator_type(base);
    const Token& name = expect(Tok::Ident, "(ім'я)");
    check_not_struct_name(name.text, name.loc);
    if (check(Tok::LParen)) {
        parse_function(t, name, extern_c, funcs);
    } else {
        if (extern_c) error_at(loc, "extern \"C\" підтримується лише для функцій");
        parse_globals(base, t, name);
    }
}

void Parser::parse_function(const Type* ret, const Token& name, bool extern_c, std::vector<FuncDecl*>& funcs) {
    if (is_ref(ret)) error_at(name.loc, "повернення посилання ще не підтримується");
    if (is_struct(ret))
        error_at(name.loc, "функція не може повертати структуру: поверни її через параметр-посилання або вказівник");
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
            check_not_struct_name(pname, ploc);
            if (check(Tok::LBracket)) {  // int a[] і int a[N] у параметрі — це int*, як у C++
                std::vector<std::uint32_t> dims;
                parse_array_dims(dims);
                if (is_ref(pt)) error_at(ploc, "масиву посилань не буває");
                pt = types_.pointer_to(apply_dims(pt, dims, 1, ploc));
            }
            if (is_struct(pt))
                error_at(ploc, "структуру " + tq(pt) + " передавай за посиланням (const " + type_name(types_.unqualified(pt)) +
                                   "&) або вказівником");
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
        case ExprKind::Var: {
            const LocalVar* v = static_cast<const VarRef*>(e)->var;
            if (v->has_const_value) return v->const_value;
            return std::nullopt;
        }
        case ExprKind::Binary: {
            auto* b = static_cast<const Binary*>(e);
            auto l = eval_const(b->lhs), r = eval_const(b->rhs);
            if (!l || !r) return std::nullopt;
            auto ul = static_cast<std::uint32_t>(*l), ur = static_cast<std::uint32_t>(*r);
            auto i32 = [](std::uint32_t v) { return static_cast<std::int32_t>(v); };
            const Type* lt = b->lhs->type;  // const не важить: is_uint дивиться на вид
            const Type* rt = b->rhs->type;
            bool uns = is_shift(b->op) ? is_uint(lt) : (is_uint(lt) || is_uint(rt));
            switch (b->op) {
                case Tok::Plus: return i32(ul + ur);
                case Tok::Minus: return i32(ul - ur);
                case Tok::Star: return i32(ul * ur);
                case Tok::Slash:
                case Tok::Percent:
                    if (*r == 0) return std::nullopt;
                    if (uns) return i32(b->op == Tok::Slash ? ul / ur : ul % ur);
                    if (*l == INT_MIN && *r == -1) return std::nullopt;
                    return b->op == Tok::Slash ? *l / *r : *l % *r;
                case Tok::Amp: return i32(ul & ur);
                case Tok::Pipe: return i32(ul | ur);
                case Tok::Caret: return i32(ul ^ ur);
                case Tok::Shl: return i32(ul << (ur & 31));
                case Tok::Shr: return uns ? i32(ul >> (ur & 31)) : (*l >> (ur & 31));
                case Tok::Eq: return i32(*l == *r);
                case Tok::Ne: return i32(*l != *r);
                case Tok::Lt: return i32(uns ? ul < ur : *l < *r);
                case Tok::Le: return i32(uns ? ul <= ur : *l <= *r);
                case Tok::Gt: return i32(uns ? ul > ur : *l > *r);
                case Tok::Ge: return i32(uns ? ul >= ur : *l >= *r);
                default: return std::nullopt;
            }
        }
        case ExprKind::Logical: {
            auto* b = static_cast<const Logical*>(e);
            auto l = eval_const(b->lhs), r = eval_const(b->rhs);
            if (!l || !r) return std::nullopt;
            return static_cast<std::int32_t>(b->op == Tok::AndAnd ? (*l && *r) : (*l || *r));
        }
        case ExprKind::Conditional: {
            auto* c = static_cast<const Conditional*>(e);
            auto cond = eval_const(c->cond);
            if (!cond) return std::nullopt;
            return eval_const(*cond ? c->then_value : c->else_value);
        }
        case ExprKind::Unary: {
            auto* u = static_cast<const Unary*>(e);
            auto v = eval_const(u->operand);
            if (!v) return std::nullopt;
            if (u->op == Tok::Minus) return static_cast<std::int32_t>(0u - static_cast<std::uint32_t>(*v));
            if (u->op == Tok::Tilde) return ~*v;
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
        LocalVar* v = arena_.make<LocalVar>();
        v->name = name->text;
        v->type = t;
        v->loc = name->loc;
        v->is_global = true;
        v->addressed = true;
        check_not_struct_name(name->text, name->loc);
        if (check(Tok::LBracket)) {
            std::vector<InitItem> items;
            v->type = parse_array_var(t, *name, items, /*global=*/true);
            v->global_items = arena_.copy_array(items);
        } else if (is_struct(t)) {
            std::vector<InitItem> items;
            Expr* unused = nullptr;
            parse_struct_init(t, *name, items, /*global=*/true, &unused);
            v->global_items = arena_.copy_array(items);
        } else if (is_void(t)) {
            error_at(name->loc, "змінна не може мати тип void");
        } else if (is_ref(t)) {
            error_at(name->loc, "глобальні посилання ще не підтримуються");
        } else if (match(Tok::Assign)) {
            Expr* init = convert(parse_assign(), types_.unqualified(t), "у початковому значенні");
            auto c = eval_const(init);
            if (!c && is_pointer(t) && const_address(init, v->init_addr)) c = 0;  // const char* s = "...";
            if (!c)
                error_at(init->loc, "глобальна змінна приймає лише сталий вираз (число, true/false, nullptr, \"рядок\")");
            v->const_init = narrow(t, *c);
            if (t->is_const && !v->init_addr) {  // const int N = 8; — годиться для розміру масиву
                v->has_const_value = true;
                v->const_value = v->const_init;
            }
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
        case Tok::KwConst:
        case Tok::KwChar:
        case Tok::KwUnsigned:
        case Tok::KwEnum:
        case Tok::KwStruct: return parse_var_decl();
        case Tok::KwSwitch: return parse_switch();
        case Tok::KwCase:
        case Tok::KwDefault: error_at(loc, std::string(tok_name(peek().kind)) + " поза switch");
        case Tok::KwIf: return parse_if();
        case Tok::KwWhile: return parse_while();
        case Tok::KwFor: return parse_for();
        case Tok::KwReturn: return parse_return();
        case Tok::KwDelete: return parse_delete();
        case Tok::KwBreak:
        case Tok::KwContinue: {
            bool brk = advance().kind == Tok::KwBreak;
            if (brk ? loop_depth_ + switch_depth_ == 0 : loop_depth_ == 0)
                error_at(loc, brk ? "'break' поза циклом і switch" : "'continue' поза циклом");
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
            if (at_type()) return parse_var_decl();  // S x; — ім'я структури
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
        VarDecl* d = node<VarDecl>();
        d->kind = StmtKind::VarDecl;
        d->loc = name.loc;
        d->init = nullptr;
        check_not_struct_name(name.text, name.loc);
        if (check(Tok::LBracket) || is_struct(type)) {
            // Масив чи структура живе в кадрі на тіньовому стеку. Неявні елементи — нулі.
            std::vector<InitItem> items;
            Expr* copy_src = nullptr;
            if (check(Tok::LBracket)) type = parse_array_var(type, name, items, /*global=*/false);
            else parse_struct_init(type, name, items, /*global=*/false, &copy_src);
            if (size_of(type) > kShadowStackSize)
                error_at(name.loc, quoted(name.text) + " (" + std::to_string(size_of(type)) +
                                       " Б) не влазить у стек на 64 КіБ: зроби змінну глобальною або виділи через new");
            d->items = arena_.copy_array(items);
            if (!copy_src && items.size() < scalar_count(type)) d->zero_fill = runtime_func("__kcc_zero", name.loc);
            d->var = new_local(name.text, type, name.loc);
            d->var->addressed = true;
            if (copy_src) {
                StructCopy* c = node<StructCopy>();
                c->kind = ExprKind::StructCopy;
                c->type = &kVoid;
                c->loc = copy_src->loc;
                c->target = make_var_ref(d->var, name.loc);
                c->source = copy_src;
                c->copier = runtime_func("__kcc_copy", name.loc);
                d->init = c;
            }
            if (!syms_.declare_var(name.text, d->var))
                error_at(name.loc, quoted(name.text) + " вже оголошено в цій області");
            decls.push_back(d);
            continue;
        }
        if (is_void(type)) error_at(name.loc, "змінна не може мати тип void");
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
        if (d->init && type->is_const && is_arith(types_.unqualified(type))) {
            if (auto c = eval_const(d->init)) {  // const int n = 8; int a[n];
                d->var->has_const_value = true;
                d->var->const_value = narrow(type, *c);
            }
        }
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

// switch (x) { case 1: ... break; case 2: case 3: ... default: ... }
// Мітки — сталі вирази; без break виконання провалюється в наступну.
Stmt* Parser::parse_switch() {
    SwitchStmt* sw = node<SwitchStmt>();
    sw->kind = StmtKind::Switch;
    sw->loc = advance().loc;
    expect(Tok::LParen, "після switch");
    sw->cond = parse_expr();
    require_value(sw->cond);
    const Type* ct = types_.unqualified(sw->cond->type);
    if (!is_arith(ct)) error_at(sw->cond->loc, "switch потребує цілого, char або enum, а маємо " + tq(sw->cond->type));
    expect(Tok::RParen, "після умови switch");
    expect(Tok::LBrace, "після switch (...)");
    SymbolTable::ScopeGuard scope(syms_);
    switch_depth_++;
    std::vector<SwitchCase> cases;
    std::vector<std::vector<Stmt*>> bodies;
    std::vector<SrcLoc> decl_at;  // де в мітці є оголошення (0 — немає)
    std::vector<bool> has_decl;
    bool seen_default = false;
    while (!check(Tok::RBrace)) {
        if (check(Tok::End)) error_at(sw->loc, "незакритий switch '{'");
        if (check(Tok::KwCase) || check(Tok::KwDefault)) {
            const Token& label = advance();
            SwitchCase c{};
            if (label.kind == Tok::KwDefault) {
                if (seen_default) error_at(label.loc, "у switch уже є default");
                seen_default = true;
                c.is_default = true;
            } else {
                Expr* v = parse_conditional();
                require_value(v);
                const Type* vt = types_.unqualified(v->type);
                if (!is_arith(vt)) error_at(v->loc, "мітка case має бути цілою, а маємо " + tq(v->type));
                if (is_enum(ct) && is_enum(vt) && vt != ct)
                    error_at(v->loc, "мітка case типу " + tq(vt) + " у switch по " + tq(ct));
                auto k = eval_const(v);
                if (!k) error_at(v->loc, "мітка case має бути сталим виразом");
                c.value = narrow(ct, *k);
                for (const SwitchCase& o : cases)
                    if (!o.is_default && o.value == c.value)
                        error_at(v->loc, "мітка case " + std::to_string(c.value) + " повторюється");
            }
            expect(Tok::Colon, "після мітки case");
            cases.push_back(c);
            bodies.emplace_back();
            decl_at.push_back(label.loc);
            has_decl.push_back(false);
            continue;
        }
        if (cases.empty()) error_at(peek().loc, "у switch інструкція до першої мітки case");
        if (at_type() && !has_decl.back()) {
            has_decl.back() = true;
            decl_at.back() = peek().loc;
        }
        bodies.back().push_back(parse_stmt());
    }
    advance();  // '}'
    switch_depth_--;
    // Як у C++: наступна мітка не може перестрибнути оголошення змінної.
    for (std::size_t i = 0; i + 1 < cases.size(); ++i)
        if (has_decl[i])
            error_at(decl_at[i], "оголошення просто в мітці case перестрибує наступна мітка: візьми гілку в { }");
    for (std::size_t i = 0; i < cases.size(); ++i) cases[i].body = arena_.copy_array(bodies[i]);
    sw->cases = arena_.copy_array(cases);
    return sw;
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
    if (is_array(e->type) || (e->kind == ExprKind::AddrOf && static_cast<const AddrOf*>(e)->decay))
        error_at(e->loc, std::string(what) + ": масив не можна присвоїти чи змінити цілим, лише його елементи");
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
    if (is_struct(e->type)) error_at(e->loc, "структура " + tq(e->type) + " не годиться " + where);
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

std::string Parser::read_string_literal() {
    std::string s(expect(Tok::StrLit, "(рядок)").text);
    while (check(Tok::StrLit)) s += advance().text;  // "ab" "cd" == "abcd", як у C++
    return s;
}

// Рядковий літерал — прихована глобальна змінна const char[N+1] з нулем у кінці.
// Однакові рядки ділять одну копію. Як і масив, у виразі стає const char*.
Expr* Parser::string_literal(const Token& first) {
    std::string s(first.text);
    while (check(Tok::StrLit)) s += advance().text;
    auto it = strings_.find(s);
    if (it != strings_.end()) return make_var_ref(it->second, first.loc);
    LocalVar* v = arena_.make<LocalVar>();
    v->type = types_.array_of(types_.with_const(&kChar, true), static_cast<std::uint32_t>(s.size() + 1));
    v->loc = first.loc;
    v->is_global = true;
    v->addressed = true;
    std::vector<InitItem> items;
    for (std::size_t i = 0; i < s.size(); ++i)
        if (s[i]) items.push_back(InitItem{static_cast<std::uint32_t>(i), &kChar, nullptr, narrow(&kChar, s[i])});
    v->global_items = arena_.copy_array(items);
    globals_.push_back(v);
    strings_.emplace(arena_.copy_string(s), v);
    return make_var_ref(v, first.loc);
}

// Сталу адресу знає лише генератор (де лягли глобальні), тож парсер лише
// запам'ятовує, адресу якої глобальної змінної треба покласти.
bool Parser::const_address(const Expr* e, const LocalVar*& var) const {
    while (e->kind == ExprKind::Cast) e = static_cast<const Cast*>(e)->operand;
    if (e->kind != ExprKind::AddrOf) return false;
    const Expr* op = static_cast<const AddrOf*>(e)->operand;
    if (op->kind != ExprKind::Var || !static_cast<const VarRef*>(op)->var->is_global) return false;
    var = static_cast<const VarRef*>(op)->var;
    return true;
}

// Масив у виразі стає вказівником на свій перший елемент (крім sizeof і &).
Expr* Parser::decay(Expr* e) {
    if (!is_array(e->type)) return e;
    if (e->kind == ExprKind::Var) static_cast<VarRef*>(e)->var->addressed = true;
    AddrOf* a = node<AddrOf>();
    a->kind = ExprKind::AddrOf;
    a->type = types_.pointer_to(e->type->pointee);
    a->loc = e->loc;
    a->operand = e;
    a->decay = true;
    return a;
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
    if (is_enum(to)) {  // з int у enum лише явно: static_cast<E>(n)
        return bad();
    }
    if (is_int(to) || is_uint(to) || is_char(to)) {  // у char значення обрізає генератор (8 біт зі знаком)
        if (is_arith(from)) return e;
        return bad();
    }
    if (is_pointer(to)) {
        if (is_nullptr(from)) return make_cast(e, to);
        if (is_pointer(from)) {
            // T* -> const T*: можна додати const до того, на що вказуємо, але не зняти.
            const Type* fp = from->pointee;
            const Type* tp = to->pointee;
            // У масиву const сидить у елементі: const int (*)[3] не стає int (*)[3].
            bool fc = array_base(fp)->is_const, tc = array_base(tp)->is_const;
            if (types_.unqualified(fp) == types_.unqualified(tp) && (!fc || tc))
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
        if (d->pointer->kind == ExprKind::FieldAddr) return d->pointer;  // &s.x — це вже адреса поля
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
        require_scalar(l, "в && чи ||");
        require_scalar(r, "в && чи ||");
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
    // bool, char і enum в арифметиці стають int, як у C++; з unsigned — unsigned.
    // Тип зсуву — тип лівого операнда, а не спільний.
    bool uns = is_shift(op) ? is_uint(lt) : (is_uint(lt) || is_uint(rt));
    e->type = is_comparison(op) ? &kBool : uns ? &kUInt : &kInt;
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
    if (is_struct(tt)) {
        // Структура копіюється байтами. Значення в такого присвоєння немає.
        if (op.kind != Tok::Assign) error_at(op.loc, std::string("для структури є лише =, а не ") + tok_name(op.kind));
        if (types_.unqualified(value->type) != tt || !is_lvalue(value))
            error_at(value->loc, "структурі " + tq(tt) + " можна присвоїти лише іншу змінну того самого типу, а маємо " +
                                     tq(value->type));
        require_complete(tt, op.loc);
        StructCopy* c = node<StructCopy>();
        c->kind = ExprKind::StructCopy;
        c->type = &kVoid;
        c->loc = op.loc;
        c->target = lhs;
        c->source = value;
        c->copier = runtime_func("__kcc_copy", op.loc);
        return c;
    }
    if (is_enum(tt) && op.kind != Tok::Assign)
        error_at(op.loc, std::string("для enum є лише =, а не ") + tok_name(op.kind) + ": результат був би int");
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
    if (at == bt && is_enum(at)) {
        type = at;  // c ? A : B лишається того самого enum
    } else if (is_arith(at) && is_arith(bt)) {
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
    Expr* e = parse_bitor();
    while (check(Tok::AndAnd)) {
        SrcLoc loc = advance().loc;
        e = make_binary(Tok::AndAnd, e, parse_bitor(), loc);
    }
    return e;
}

// Пріоритети як у C++: | нижче ^, ^ нижче &, & нижче ==.
Expr* Parser::parse_bitor() {
    Expr* e = parse_bitxor();
    while (check(Tok::Pipe)) {
        SrcLoc loc = advance().loc;
        e = make_binary(Tok::Pipe, e, parse_bitxor(), loc);
    }
    return e;
}

Expr* Parser::parse_bitxor() {
    Expr* e = parse_bitand();
    while (check(Tok::Caret)) {
        SrcLoc loc = advance().loc;
        e = make_binary(Tok::Caret, e, parse_bitand(), loc);
    }
    return e;
}

Expr* Parser::parse_bitand() {
    Expr* e = parse_equality();
    while (check(Tok::Amp)) {
        SrcLoc loc = advance().loc;
        e = make_binary(Tok::Amp, e, parse_equality(), loc);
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
    Expr* e = parse_shift();
    while (check(Tok::Lt) || check(Tok::Le) || check(Tok::Gt) || check(Tok::Ge)) {
        const Token& op = advance();
        e = make_binary(op.kind, e, parse_shift(), op.loc);
    }
    return e;
}

Expr* Parser::parse_shift() {
    Expr* e = parse_additive();
    while (check(Tok::Shl) || check(Tok::Shr)) {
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

Expr* Parser::parse_unary() { return decay(parse_unary_operand()); }

// sizeof(T), sizeof(T[N]), sizeof(x), sizeof x. Вираз не обчислюється, береться лише тип.
Expr* Parser::parse_sizeof(SrcLoc loc) {
    const Type* ty = nullptr;
    if (check(Tok::LParen) && is_type_start(1)) {
        advance();
        ty = parse_declarator_type(parse_base_type());
        if (check(Tok::LBracket)) {
            std::vector<std::uint32_t> dims;
            if (parse_array_dims(dims)) error_at(loc, "у sizeof(T[]) треба вказати розмір");
            if (is_ref(ty) || is_void(ty)) error_at(loc, "масиву з елементами " + tq(ty) + " не буває");
            ty = apply_dims(ty, dims, 0, loc);
        }
        expect(Tok::RParen, "після типу в sizeof");
    } else {
        ty = parse_unary_operand()->type;
    }
    if (is_ref(ty)) ty = ty->pointee;
    if (is_void(ty)) error_at(loc, "sizeof(void) не буває");
    require_complete(ty, loc);
    IntLit* e = node<IntLit>();
    e->kind = ExprKind::IntLit;
    e->type = &kInt;
    e->loc = loc;
    e->value = static_cast<std::int32_t>(size_of(ty));
    return e;
}

Expr* Parser::parse_unary_operand() {
    const Token& t = peek();
    switch (t.kind) {
        case Tok::Plus:
        case Tok::Minus:
        case Tok::Tilde:
        case Tok::Not: {
            advance();
            Expr* operand = parse_unary();
            require_value(operand);
            const Type* ot = types_.unqualified(operand->type);
            if (t.kind == Tok::Not) require_scalar(operand, "в !");
            if (t.kind != Tok::Not && !is_arith(ot))
                error_at(t.loc, std::string("унарний ") + tok_name(t.kind) + " не застосовний до " + tq(operand->type));
            Unary* u = node<Unary>();
            u->kind = ExprKind::Unary;
            u->loc = t.loc;
            u->op = t.kind;
            u->operand = operand;
            u->type = t.kind == Tok::Not ? &kBool : is_uint(ot) ? &kUInt : &kInt;
            return u;
        }
        case Tok::PlusPlus:
        case Tok::MinusMinus: {
            advance();
            Expr* target = parse_unary();
            require_modifiable(target, tok_name(t.kind));
            const Type* tt = types_.unqualified(target->type);
            if (!is_int(tt) && !is_char(tt) && !is_pointer(tt))
                error_at(t.loc, "++/-- лише для int, char і вказівників (для bool заборонено з C++17)");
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
            Expr* operand = parse_unary_operand();  // &a для масиву — вказівник на весь масив
            if (!is_array(operand->type)) require_lvalue(operand, "взяття адреси &");
            return make_addr_of(operand, t.loc);
        }
        case Tok::KwNew: advance(); return parse_new(t.loc);
        case Tok::KwSizeof: advance(); return parse_sizeof(t.loc);
        default: return parse_postfix();
    }
}

Expr* Parser::parse_new(SrcLoc loc) {
    if (!at_type()) error_at(peek().loc, "після new очікувався тип");
    const Type* elem = parse_type_id();
    if (is_void(elem)) error_at(loc, "new void не буває");
    require_complete(elem, loc);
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
            if (is_struct(elem)) error_at(loc, "new S(v) для структури не підтримується: new S() дає нулі");
            n->init = convert(parse_assign(), types_.unqualified(elem), "у new");
        }
        expect(Tok::RParen, "після ініціалізатора new");
    }
    if (elem->is_const && !n->init && !n->zero) error_at(loc, "new const-об'єкта потребує ініціалізатора");
    n->allocator = runtime_func("__kcc_new", loc);
    n->zero_fill = n->zero && (n->count || is_struct(elem)) ? runtime_func("__kcc_zero", loc) : nullptr;
    return n;
}

Expr* Parser::parse_postfix() {
    Expr* e = parse_primary();
    for (;;) {
        if (check(Tok::LBracket)) {
            SrcLoc loc = advance().loc;
            e = decay(e);
            Expr* index = parse_expr();
            expect(Tok::RBracket, "після індексу");
            require_value(e);
            if (!is_pointer(e->type)) error_at(loc, "індексувати можна лише масив або вказівник, а маємо " + tq(e->type));
            if (!is_arith(index->type)) error_at(loc, "індекс має бути цілим, а маємо " + tq(index->type));
            e = make_deref(make_binary(Tok::Plus, e, index, loc), loc);  // p[i] == *(p + i)
        } else if (check(Tok::Dot) || check(Tok::Arrow)) {
            const Token& op = advance();
            e = make_member(e, op);
        } else if (check(Tok::PlusPlus) || check(Tok::MinusMinus)) {
            const Token& t = advance();
            require_modifiable(e, tok_name(t.kind));
            const Type* tt = types_.unqualified(e->type);
            if (!is_int(tt) && !is_char(tt) && !is_pointer(tt))
                error_at(t.loc, "++/-- лише для int, char і вказівників (для bool заборонено з C++17)");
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

// s.x і p->x: адреса поля = адреса структури + зміщення; результат — lvalue поля.
Expr* Parser::make_member(Expr* e, const Token& op) {
    const Token& fname = expect(Tok::Ident, "(ім'я поля)");
    Expr* base = nullptr;
    bool check_null = true;
    if (op.kind == Tok::Dot) {
        if (!is_struct(e->type)) {
            if (is_pointer(decay(e)->type) && is_struct(decay(e)->type->pointee))
                error_at(op.loc, "це вказівник на структуру: пиши ->, а не .");
            error_at(op.loc, "'.' потребує структури, а маємо " + tq(e->type));
        }
        // (*p).x має перевірити p на nullptr, як і p->x; s.x чи r.x — ні.
        check_null = e->kind == ExprKind::Deref && !static_cast<Deref*>(e)->from_reference;
        base = make_addr_of(e, op.loc);
    } else {
        e = decay(e);
        if (!is_pointer(e->type) || !is_struct(e->type->pointee))
            error_at(op.loc, "'->' потребує вказівника на структуру, а маємо " + tq(e->type));
        base = e;
    }
    const Type* st = base->type->pointee;
    require_complete(st, op.loc);
    const Field* field = nullptr;
    for (const Field& f : st->record->fields)
        if (f.name == fname.text) field = &f;
    if (!field) error_at(fname.loc, "у структурі " + quoted(st->record->name) + " немає поля " + quoted(fname.text));
    const Type* ft = st->is_const ? types_.with_const(field->type, true) : field->type;
    FieldAddr* fa = node<FieldAddr>();
    fa->kind = ExprKind::FieldAddr;
    fa->type = types_.pointer_to(ft);
    fa->loc = op.loc;
    fa->base = base;
    fa->offset = field->offset;
    fa->check_null = check_null;
    return make_deref(fa, fname.loc, /*from_reference=*/true);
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
            if (!t.is_unsigned && t.value > 2147483647LL) error_at(t.loc, "число не влазить в int");
            IntLit* e = node<IntLit>();
            e->kind = ExprKind::IntLit;
            e->type = t.is_unsigned ? &kUInt : &kInt;
            e->loc = t.loc;
            e->value = static_cast<std::int32_t>(static_cast<std::uint32_t>(t.value));
            return e;
        }
        case Tok::CharLit: {
            IntLit* e = node<IntLit>();
            e->kind = ExprKind::IntLit;
            e->type = &kChar;
            e->loc = t.loc;
            e->value = static_cast<std::int32_t>(t.value);
            return e;
        }
        case Tok::StrLit: return string_literal(t);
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
        case Tok::KwStaticCast: {  // лише між цілими типами й enum
            expect(Tok::Lt, "після static_cast");
            const Type* to = types_.unqualified(parse_type_id());
            expect(Tok::Gt, "після типу в static_cast");
            expect(Tok::LParen, "після static_cast<...>");
            Expr* v = parse_expr();
            expect(Tok::RParen, "після виразу в static_cast");
            require_value(v);
            if (!is_arith(to) || !is_arith(types_.unqualified(v->type)))
                error_at(t.loc, "static_cast з " + tq(v->type) + " на " + tq(to) +
                                    " не підтримується: лише між int, char, bool і enum");
            Cast* c = node<Cast>();
            c->kind = ExprKind::Cast;
            c->type = to;
            c->loc = t.loc;
            c->operand = v;
            return c;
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
            // (a) — це все ще масив: sizeof((a)) рахує весь масив, а не вказівник.
            if (e->kind == ExprKind::AddrOf && static_cast<AddrOf*>(e)->decay) return static_cast<AddrOf*>(e)->operand;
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
            if (sym->var->is_enumerator) {  // значення enum — просто стала
                IntLit* e = node<IntLit>();
                e->kind = ExprKind::IntLit;
                e->type = sym->var->type;
                e->loc = t.loc;
                e->value = sym->var->const_value;
                return e;
            }
            return make_var_ref(sym->var, t.loc);
        }
        default:
            error_at(t.loc, std::string("очікувався вираз, а маємо ") + tok_name(t.kind));
    }
}

}  // namespace kcc
