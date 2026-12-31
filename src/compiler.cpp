#include "compiler.hpp"

#include "backend.hpp"
#include "lexer.hpp"
#include "parser.hpp"

namespace kcc {

CompileResult compile(std::string_view source, bool want_wat) {
    ChunkArena arena;  // одна арена на одну компіляцію: дерево, рядки, Span-и
    StringInterner interner(arena);
    std::vector<Token> tokens = Lexer(source, interner).tokenize();

    Parser parser(tokens, arena);
    Program program = parser.parse_program();

    auto backend = make_wasm_backend(want_wat);
    CodegenOutput out = backend->generate(program);

    CompileResult r;
    r.wasm = std::move(out.binary);
    r.wat = std::move(out.text);
    r.arena = arena.stats();
    r.symbols = parser.symbol_stats();
    return r;
}  // тут арена звільняє все дерево одним махом

}  // namespace kcc
