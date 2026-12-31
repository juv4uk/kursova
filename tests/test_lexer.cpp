// Лексер: токени, коментарі, інтернування імен, помилки.
#include <string>
#include <vector>

#include "check.hpp"
#include "lexer.hpp"

using namespace kcc;

namespace {

std::vector<Token> lex(StringInterner& in, const std::string& s) { return Lexer(s, in).tokenize(); }

bool lex_fails(const std::string& s, const std::string& expected) {
    ChunkArena a;
    StringInterner in(a);
    try {
        lex(in, s);
    } catch (const CompileError& e) {
        return std::string(e.what()).find(expected) != std::string::npos;
    }
    return false;
}

}  // namespace

int main() {
    ChunkArena arena;
    StringInterner in(arena);

    auto t = lex(in, "int x = 42; // коментар\n/* ще\nодин */ x += x++ <= 7 && !b;");
    std::vector<Tok> kinds;
    for (auto& tok : t) kinds.push_back(tok.kind);
    std::vector<Tok> want = {Tok::KwInt,  Tok::Ident,     Tok::Assign, Tok::IntLit, Tok::Semi,
                             Tok::Ident,  Tok::PlusAssign, Tok::Ident, Tok::PlusPlus, Tok::Le,
                             Tok::IntLit, Tok::AndAnd,    Tok::Not,    Tok::Ident,  Tok::Semi, Tok::End};
    CHECK(kinds == want);
    CHECK(t[3].value == 42);
    CHECK(t[5].loc.line == 3 && t[5].loc.col == 9);

    // однакові імена — один і той самий рядок в арені
    CHECK(t[1].text.data() == t[5].text.data());
    CHECK(t[1].text.data() == t[7].text.data());
    CHECK(t[1].text.data() != t[13].text.data());

    // ім'я живе в арені, а не в тексті програми
    std::string src = "foo";
    auto t2 = lex(in, src);
    src[0] = 'X';
    CHECK(t2[0].text == "foo");
    CHECK(t2[0].text.data() == in.intern("foo").data());

    auto t3 = lex(in, "extern \"C\"");
    CHECK(t3[0].kind == Tok::KwExtern && t3[1].kind == Tok::StrLit && t3[1].text == "C");

    CHECK(lex_fails("int @", "незнайомий символ"));
    CHECK(lex_fails("/* без кінця", "незакритий коментар"));
    CHECK(lex_fails("99999999999", "не влазить"));
    CHECK(lex_fails("#include <cstdio>", "препроцесор"));
    CHECK(lex_fails("12abc", "суфіксів"));
    CHECK(lex_fails("0x", "шістнадцяткові"));

    auto t4 = lex(in, "a | b ^ ~c << 2 >> 1 &= |= ^= <<= >>= 0x7Fu 4294967295u 0xFFFFFFFF");
    std::vector<Tok> k4;
    for (auto& tok : t4) k4.push_back(tok.kind);
    std::vector<Tok> w4 = {Tok::Ident, Tok::Pipe, Tok::Ident, Tok::Caret, Tok::Tilde, Tok::Ident, Tok::Shl,
                           Tok::IntLit, Tok::Shr, Tok::IntLit, Tok::AmpAssign, Tok::PipeAssign, Tok::CaretAssign,
                           Tok::ShlAssign, Tok::ShrAssign, Tok::IntLit, Tok::IntLit, Tok::IntLit, Tok::End};
    CHECK(k4 == w4);
    CHECK(t4[15].value == 127 && t4[15].is_unsigned);
    CHECK(t4[16].value == 4294967295LL && t4[16].is_unsigned);
    CHECK(t4[17].value == 4294967295LL && t4[17].is_unsigned);  // шістнадцяткове понад int — unsigned
    CHECK(!t4[7].is_unsigned);

    return check_report("test_lexer");
}
