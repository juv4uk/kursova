// Лексер: текст -> послідовність токенів.
// Імена й рядки копіюються в арену й інтернуються: однакові імена мають
// однаковий вказівник data(), тож їх можна порівнювати швидко.
#pragma once

#include <cstdint>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "chunk_arena.hpp"
#include "diag.hpp"

namespace kcc {

enum class Tok {
    End,
    Ident,
    IntLit,
    CharLit,
    StrLit,
    // ключові слова
    KwInt, KwBool, KwVoid, KwTrue, KwFalse, KwIf, KwElse, KwWhile, KwFor,
    KwReturn, KwBreak, KwContinue, KwExtern,
    KwConst, KwNullptr, KwNew, KwDelete, KwSizeof, KwReinterpretCast, KwStruct, KwChar,
    KwEnum, KwSwitch, KwCase, KwDefault, KwStaticCast, KwUnsigned,
    // розділювачі
    LParen, RParen, LBrace, RBrace, LBracket, RBracket, Semi, Comma, Question, Colon, Dot, Arrow,
    // оператори
    Plus, Minus, Star, Slash, Percent,
    PlusPlus, MinusMinus,
    Assign, PlusAssign, MinusAssign, StarAssign, SlashAssign, PercentAssign,
    Eq, Ne, Lt, Le, Gt, Ge,
    AndAnd, OrOr, Not, Amp,
    Pipe, Caret, Tilde, Shl, Shr,
    AmpAssign, PipeAssign, CaretAssign, ShlAssign, ShrAssign,
};

const char* tok_name(Tok t);

struct Token {
    Tok kind = Tok::End;
    SrcLoc loc;
    std::string_view text;   // для Ident/StrLit — інтернований рядок в арені
    std::int64_t value = 0;  // для IntLit
    bool is_unsigned = false;  // 0xFFFFFFFF, 10u: тип unsigned
};

class StringInterner {
public:
    explicit StringInterner(ChunkArena& arena) : arena_(arena) {}
    std::string_view intern(std::string_view s);

private:
    ChunkArena& arena_;
    std::unordered_map<std::string_view, std::string_view> map_;
};

class Lexer {
public:
    Lexer(std::string_view source, StringInterner& interner);
    std::vector<Token> tokenize();

private:
    Token next();
    void skip_space_and_comments();
    char peek(std::size_t ahead = 0) const;
    char advance();
    bool match(char c);
    [[noreturn]] void error(const std::string& msg) const;

    std::string_view src_;
    std::size_t pos_ = 0;
    SrcLoc loc_;
    StringInterner& interner_;
};

}  // namespace kcc
