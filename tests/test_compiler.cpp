// Конвеєр цілком: заголовок модуля, області видимості, пул символів, помилки.
#include <algorithm>
#include <iterator>
#include <string>

#include "check.hpp"
#include "compiler.hpp"
#include "diag.hpp"

using namespace kcc;

namespace {

std::string error_of(const std::string& src) {
    try {
        compile(src, false);
    } catch (const CompileError& e) {
        return e.what();
    }
    return "";
}

bool has(const std::string& s, const char* sub) { return s.find(sub) != std::string::npos; }

}  // namespace

int main() {
    const char* prog = R"(
        int sq(int x) { return x * x; }
        int main() {
            int s = 0;
            for (int i = 0; i < 4; ++i) { int t = sq(i); s += t; }
            { int s = 100; s = s + 1; }   // затінення у вкладеному блоці
            return s;
        })";
    CompileResult r = compile(prog, true);
    const unsigned char magic[] = {0x00, 0x61, 0x73, 0x6d, 0x01, 0x00, 0x00, 0x00};
    CHECK(r.wasm.size() > 8);
    CHECK(std::equal(std::begin(magic), std::end(magic), r.wasm.begin()));
    CHECK(has(r.wat, "(func $sq"));
    CHECK(has(r.wat, "i32.mul"));
    CHECK(has(r.wat, "(export \"main\")"));

    // Таблиця символів: рахуємо відносно найменшої програми, бо вбудований
    // рантайм теж оголошує символи. Нові глобальні — лише sq; локальні знищено
    // на виході з блоків, а комірки сусідніх блоків перевикористовуються.
    CompileResult base = compile("int main() { return 0; }", false);
    CHECK(r.symbols.live == base.symbols.live + 1);           // + sq
    CHECK(r.symbols.created == base.symbols.created + 6);     // sq, x, s, i, t, s
    CHECK(r.symbols.peak < r.symbols.created);
    CHECK(r.arena.bytes_used > 0);
    CHECK(r.arena.destructors == 0);  // вузли дерева тривіальні: звільнення — один захід

    // Вказівники й посилання: змінна, адресу якої беруть, живе в кадрі.
    CompileResult p = compile("int main() { int a = 1; int* p = &a; int& r = a; r += *p; return a; }", true);
    CHECK(has(p.wat, "global.get $sp"));
    CHECK(has(p.wat, "i32.store"));
    // Без new у модулі немає алокатора.
    CHECK(!has(p.wat, "__kcc_new"));
    CompileResult h = compile("int main() { int* p = new int(3); int v = *p; delete p; return v; }", true);
    CHECK(has(h.wat, "call $__kcc_new"));
    CHECK(has(h.wat, "(export \"__kcc_heap_live_blocks\")"));

    CHECK(has(error_of("int main() { return y; }"), "'y' не оголошено"));
    CHECK(has(error_of("int main() { int a; int a; return 0; }"), "вже оголошено"));
    CHECK(error_of("int main() { int a = 1; { int a = 2; } return a; }").empty());
    CHECK(has(error_of("int main() { { int b = 1; } return b; }"), "'b' не оголошено"));
    CHECK(has(error_of("int main() { break; }"), "поза циклом"));
    CHECK(has(error_of("int f(int a); int main() { return f(); }"), "чекає 1"));
    CHECK(has(error_of("int f() { return 1; }"), "немає визначення функції main"));
    CHECK(has(error_of("void f() {} int main() { return f(); }"), "void"));

    return check_report("test_compiler");
}
