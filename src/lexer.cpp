#include "lexer.hpp"

#include <cctype>
#include <string>

namespace kcc {

const char* tok_name(Tok t) {
    switch (t) {
        case Tok::End: return "кінець файлу";
        case Tok::Ident: return "ім'я";
        case Tok::IntLit: return "число";
        case Tok::StrLit: return "рядок";
        case Tok::CharLit: return "символ";
        case Tok::KwChar: return "'char'";
        case Tok::KwEnum: return "'enum'";
        case Tok::KwSwitch: return "'switch'";
        case Tok::KwCase: return "'case'";
        case Tok::KwDefault: return "'default'";
        case Tok::KwStaticCast: return "'static_cast'";
        case Tok::KwUnsigned: return "'unsigned'";
        case Tok::Pipe: return "'|'";
        case Tok::Caret: return "'^'";
        case Tok::Tilde: return "'~'";
        case Tok::Shl: return "'<<'";
        case Tok::Shr: return "'>>'";
        case Tok::AmpAssign: return "'&='";
        case Tok::PipeAssign: return "'|='";
        case Tok::CaretAssign: return "'^='";
        case Tok::ShlAssign: return "'<<='";
        case Tok::ShrAssign: return "'>>='";
        case Tok::KwInt: return "'int'";
        case Tok::KwBool: return "'bool'";
        case Tok::KwVoid: return "'void'";
        case Tok::KwTrue: return "'true'";
        case Tok::KwFalse: return "'false'";
        case Tok::KwIf: return "'if'";
        case Tok::KwElse: return "'else'";
        case Tok::KwWhile: return "'while'";
        case Tok::KwFor: return "'for'";
        case Tok::KwReturn: return "'return'";
        case Tok::KwBreak: return "'break'";
        case Tok::KwContinue: return "'continue'";
        case Tok::KwExtern: return "'extern'";
        case Tok::KwConst: return "'const'";
        case Tok::KwNullptr: return "'nullptr'";
        case Tok::KwNew: return "'new'";
        case Tok::KwDelete: return "'delete'";
        case Tok::KwSizeof: return "'sizeof'";
        case Tok::KwReinterpretCast: return "'reinterpret_cast'";
        case Tok::KwStruct: return "'struct'";
        case Tok::Dot: return "'.'";
        case Tok::Arrow: return "'->'";
        case Tok::LBracket: return "'['";
        case Tok::RBracket: return "']'";
        case Tok::Amp: return "'&'";
        case Tok::LParen: return "'('";
        case Tok::RParen: return "')'";
        case Tok::LBrace: return "'{'";
        case Tok::RBrace: return "'}'";
        case Tok::Semi: return "';'";
        case Tok::Comma: return "','";
        case Tok::Question: return "'?'";
        case Tok::Colon: return "':'";
        case Tok::Plus: return "'+'";
        case Tok::Minus: return "'-'";
        case Tok::Star: return "'*'";
        case Tok::Slash: return "'/'";
        case Tok::Percent: return "'%'";
        case Tok::PlusPlus: return "'++'";
        case Tok::MinusMinus: return "'--'";
        case Tok::Assign: return "'='";
        case Tok::PlusAssign: return "'+='";
        case Tok::MinusAssign: return "'-='";
        case Tok::StarAssign: return "'*='";
        case Tok::SlashAssign: return "'/='";
        case Tok::PercentAssign: return "'%='";
        case Tok::Eq: return "'=='";
        case Tok::Ne: return "'!='";
        case Tok::Lt: return "'<'";
        case Tok::Le: return "'<='";
        case Tok::Gt: return "'>'";
        case Tok::Ge: return "'>='";
        case Tok::AndAnd: return "'&&'";
        case Tok::OrOr: return "'||'";
        case Tok::Not: return "'!'";
    }
    return "?";
}

std::string_view StringInterner::intern(std::string_view s) {
    auto it = map_.find(s);
    if (it != map_.end()) return it->second;
    std::string_view copy = arena_.copy_string(s);
    map_.emplace(copy, copy);  // ключ теж вказує в арену, а не в джерело
    return copy;
}

Lexer::Lexer(std::string_view source, StringInterner& interner) : src_(source), interner_(interner) {}

char Lexer::peek(std::size_t ahead) const {
    return pos_ + ahead < src_.size() ? src_[pos_ + ahead] : '\0';
}

char Lexer::advance() {
    if (pos_ >= src_.size()) return '\0';  // за кінцем тексту — нуль, без виходу за межі
    char c = src_[pos_++];
    if (c == '\n') {
        loc_.line++;
        loc_.col = 1;
    } else if ((static_cast<unsigned char>(c) & 0xC0) != 0x80) {
        loc_.col++;  // байти-продовження UTF-8 колонку не рухають
    }
    return c;
}

bool Lexer::match(char c) {
    if (peek() != c) return false;
    advance();
    return true;
}

void Lexer::error(const std::string& msg) const { fail(loc_, msg); }

void Lexer::skip_space_and_comments() {
    for (;;) {
        char c = peek();
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            advance();
        } else if (c == '/' && peek(1) == '/') {
            while (peek() != '\n' && peek() != '\0') advance();
        } else if (c == '/' && peek(1) == '*') {
            SrcLoc start = loc_;
            advance();
            advance();
            while (!(peek() == '*' && peek(1) == '/')) {
                if (peek() == '\0') fail(start, "незакритий коментар /*");
                advance();
            }
            advance();
            advance();
        } else if (c == '#') {
            error("препроцесор не підтримується в цій версії");
        } else {
            return;
        }
    }
}

std::vector<Token> Lexer::tokenize() {
    std::vector<Token> out;
    for (;;) {
        Token t = next();
        out.push_back(t);
        if (t.kind == Tok::End) break;
    }
    return out;
}

Token Lexer::next() {
    skip_space_and_comments();
    Token t;
    t.loc = loc_;
    if (pos_ >= src_.size()) return t;

    char c = advance();

    if (std::isalpha(static_cast<unsigned char>(c)) || c == '_') {
        std::size_t start = pos_ - 1;
        while (std::isalnum(static_cast<unsigned char>(peek())) || peek() == '_') advance();
        std::string_view word = src_.substr(start, pos_ - start);
        static const std::unordered_map<std::string_view, Tok> keywords = {
            {"int", Tok::KwInt},       {"bool", Tok::KwBool},     {"void", Tok::KwVoid},
            {"true", Tok::KwTrue},     {"false", Tok::KwFalse},   {"if", Tok::KwIf},
            {"else", Tok::KwElse},     {"while", Tok::KwWhile},   {"for", Tok::KwFor},
            {"return", Tok::KwReturn}, {"break", Tok::KwBreak},   {"continue", Tok::KwContinue},
            {"extern", Tok::KwExtern},   {"const", Tok::KwConst},   {"nullptr", Tok::KwNullptr},
            {"new", Tok::KwNew},         {"delete", Tok::KwDelete}, {"sizeof", Tok::KwSizeof},
            {"reinterpret_cast", Tok::KwReinterpretCast}, {"struct", Tok::KwStruct}, {"char", Tok::KwChar},
            {"enum", Tok::KwEnum}, {"switch", Tok::KwSwitch}, {"case", Tok::KwCase}, {"default", Tok::KwDefault},
            {"static_cast", Tok::KwStaticCast}, {"unsigned", Tok::KwUnsigned},
        };
        auto it = keywords.find(word);
        if (it != keywords.end()) {
            t.kind = it->second;
        } else {
            t.kind = Tok::Ident;
            t.text = interner_.intern(word);
        }
        return t;
    }

    if (std::isdigit(static_cast<unsigned char>(c))) {
        // Десяткові й шістнадцяткові (0x7f), суфікс u — unsigned. Шістнадцяткове
        // число понад int, але в межах unsigned, саме стає unsigned, як у C++.
        std::int64_t v = 0;
        bool hex = c == '0' && (peek() == 'x' || peek() == 'X');
        if (hex) {
            advance();
            if (!std::isxdigit(static_cast<unsigned char>(peek()))) error("після 0x мають іти шістнадцяткові цифри");
            while (std::isxdigit(static_cast<unsigned char>(peek()))) {
                char d = advance();
                v = v * 16 + (std::isdigit(static_cast<unsigned char>(d)) ? d - '0' : (d | 0x20) - 'a' + 10);
                if (v > 0xFFFFFFFFLL) error("число не влазить в unsigned");
            }
        } else {
            v = c - '0';
            while (std::isdigit(static_cast<unsigned char>(peek()))) {
                v = v * 10 + (advance() - '0');
                if (v > 0xFFFFFFFFLL) error("число не влазить в unsigned");
            }
        }
        bool u = match('u') || match('U');
        if (std::isalnum(static_cast<unsigned char>(peek())) || peek() == '_')
            error("з суфіксів чисел підтримується лише u");
        if (!u && !hex && v > 2147483648LL) error("число не влазить в int (для більшого пиши суфікс u)");
        t.kind = Tok::IntLit;
        t.value = v;
        t.is_unsigned = u || (hex && v > 2147483647LL);
        return t;
    }

    if (c == '\'') {  // символьний літерал: лише ASCII, тип — char
        char ch = advance();
        if (ch == '\\') {
            char e = advance();
            switch (e) {
                case 'n': ch = '\n'; break;
                case 't': ch = '\t'; break;
                case 'r': ch = '\r'; break;
                case '\\': ch = '\\'; break;
                case '\'': ch = '\''; break;
                case '"': ch = '"'; break;
                case '0': ch = '\0'; break;
                default: error(std::string("невідома послідовність \\") + e);
            }
        } else if (ch == '\'' || ch == '\n' || ch == '\0' || (static_cast<unsigned char>(ch) & 0x80)) {
            error("символьний літерал має бути одним ASCII-символом");
        }
        if (!match('\'')) error("незакритий символьний літерал");
        t.kind = Tok::CharLit;
        t.value = ch;
        return t;
    }

    if (c == '"') {
        std::string buf;
        while (peek() != '"') {
            if (peek() == '\0' || peek() == '\n') error("незакритий рядок");
            char ch = advance();
            if (ch == '\\') {
                char e = advance();
                switch (e) {
                    case 'n': ch = '\n'; break;
                    case 't': ch = '\t'; break;
                    case 'r': ch = '\r'; break;
                    case '\\': ch = '\\'; break;
                    case '"': ch = '"'; break;
                    case '\'': ch = '\''; break;
                    case '0': ch = '\0'; break;
                    default: error(std::string("невідома послідовність \\") + e);
                }
            }
            buf.push_back(ch);
        }
        advance();
        t.kind = Tok::StrLit;
        t.text = interner_.intern(buf);
        return t;
    }

    switch (c) {
        case '(': t.kind = Tok::LParen; break;
        case ')': t.kind = Tok::RParen; break;
        case '{': t.kind = Tok::LBrace; break;
        case '}': t.kind = Tok::RBrace; break;
        case '[': t.kind = Tok::LBracket; break;
        case ']': t.kind = Tok::RBracket; break;
        case ';': t.kind = Tok::Semi; break;
        case ',': t.kind = Tok::Comma; break;
        case '?': t.kind = Tok::Question; break;
        case ':': t.kind = Tok::Colon; break;
        case '.': t.kind = Tok::Dot; break;
        case '+': t.kind = match('+') ? Tok::PlusPlus : match('=') ? Tok::PlusAssign : Tok::Plus; break;
        case '-':
            t.kind = match('-') ? Tok::MinusMinus : match('=') ? Tok::MinusAssign : match('>') ? Tok::Arrow : Tok::Minus;
            break;
        case '*': t.kind = match('=') ? Tok::StarAssign : Tok::Star; break;
        case '/': t.kind = match('=') ? Tok::SlashAssign : Tok::Slash; break;
        case '%': t.kind = match('=') ? Tok::PercentAssign : Tok::Percent; break;
        case '=': t.kind = match('=') ? Tok::Eq : Tok::Assign; break;
        case '!': t.kind = match('=') ? Tok::Ne : Tok::Not; break;
        case '<':
            if (match('<')) t.kind = match('=') ? Tok::ShlAssign : Tok::Shl;
            else t.kind = match('=') ? Tok::Le : Tok::Lt;
            break;
        case '>':
            if (match('>')) t.kind = match('=') ? Tok::ShrAssign : Tok::Shr;
            else t.kind = match('=') ? Tok::Ge : Tok::Gt;
            break;
        case '&': t.kind = match('&') ? Tok::AndAnd : match('=') ? Tok::AmpAssign : Tok::Amp; break;
        case '|': t.kind = match('|') ? Tok::OrOr : match('=') ? Tok::PipeAssign : Tok::Pipe; break;
        case '^': t.kind = match('=') ? Tok::CaretAssign : Tok::Caret; break;
        case '~': t.kind = Tok::Tilde; break;
        default:
            fail(t.loc, std::string("незнайомий символ '") + c + "'");
    }
    return t;
}

}  // namespace kcc
