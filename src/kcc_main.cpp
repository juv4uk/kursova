// kcc — драйвер компілятора.
//
//   kcc prog.cpp [-o prog.wasm]      бінарний WebAssembly
//   kcc prog.cpp -S [-o prog.wat]    текстовий лістинг WAT
//   kcc prog.cpp --html [-o p.html]  одна HTML-сторінка з вшитою програмою
//   kcc prog.cpp --stats             ще й статистика арени й пулу
//   kcc --browser-page out.html --compiler-wasm kcc.wasm [приклади.cpp ...]
//                                    сторінка з самим компілятором усередині
#include <fstream>
#include <iostream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

#include "compiler.hpp"
#include "diag.hpp"
#include "html_page.hpp"

namespace {

bool read_file(const std::string& path, std::string& out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    return true;
}

bool write_file(const std::string& path, const void* data, std::size_t size) {
    std::ofstream out(path, std::ios::binary);
    if (!out) return false;
    out.write(static_cast<const char*>(data), static_cast<std::streamsize>(size));
    return static_cast<bool>(out);
}

std::string stem_of(const std::string& path) {
    std::size_t slash = path.find_last_of('/');
    std::string name = slash == std::string::npos ? path : path.substr(slash + 1);
    std::size_t dot = name.find_last_of('.');
    return dot == std::string::npos ? name : name.substr(0, dot);
}

std::string replace_ext(const std::string& path, const std::string& ext) {
    std::size_t slash = path.find_last_of('/');
    std::size_t dot = path.find_last_of('.');
    if (dot == std::string::npos || (slash != std::string::npos && dot < slash)) return path + ext;
    return path.substr(0, dot) + ext;
}

int usage() {
    std::cerr << "використання:\n"
                 "  kcc <файл.cpp> [-o вихід] [-S | --html] [--stats]\n"
                 "  kcc --browser-page <out.html> --compiler-wasm <kcc.wasm> [--build-info <текст>] [приклад.cpp ...]\n";
    return 2;
}

int browser_page(int argc, char** argv) {
    std::string out_path, compiler_path, build_info;
    std::vector<std::string> examples;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--browser-page" && i + 1 < argc) out_path = argv[++i];
        else if (a == "--compiler-wasm" && i + 1 < argc) compiler_path = argv[++i];
        else if (a == "--build-info" && i + 1 < argc) build_info = argv[++i];  // час збірки й коміт (з CI)
        else examples.push_back(a);
    }
    if (out_path.empty() || compiler_path.empty()) return usage();
    std::string blob;
    if (!read_file(compiler_path, blob)) {
        std::cerr << "kcc: не можу прочитати " << compiler_path << "\n";
        return 1;
    }
    std::vector<std::uint8_t> compiler(blob.begin(), blob.end());
    std::vector<kcc::Example> ex;
    for (const auto& p : examples) {
        std::string src;
        if (!read_file(p, src)) {
            std::cerr << "kcc: не можу прочитати " << p << "\n";
            return 1;
        }
        std::string in;
        read_file(replace_ext(p, ".in"), in);  // необов'язковий ввід для getchar
        ex.push_back({stem_of(p), src, in});
    }
    std::string page = kcc::make_compiler_page(compiler, ex, build_info);
    if (!write_file(out_path, page.data(), page.size())) {
        std::cerr << "kcc: не можу записати " << out_path << "\n";
        return 1;
    }
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    for (int i = 1; i < argc; ++i)
        if (std::string(argv[i]) == "--browser-page") return browser_page(argc, argv);

    std::string input, output;
    bool text = false, html = false, stats = false;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "-o" && i + 1 < argc) output = argv[++i];
        else if (a == "-S") text = true;
        else if (a == "--html") html = true;
        else if (a == "--stats") stats = true;
        else if (!a.empty() && a[0] == '-') return usage();
        else if (input.empty()) input = a;
        else return usage();
    }
    if (input.empty() || (text && html)) return usage();

    std::string source;
    if (!read_file(input, source)) {
        std::cerr << "kcc: не можу прочитати " << input << "\n";
        return 1;
    }

    kcc::CompileResult r;
    try {
        r = kcc::compile(source, text || html);
    } catch (const kcc::CompileError& e) {
        std::cerr << input << ":" << e.loc().line << ":" << e.loc().col << ": помилка: " << e.what() << "\n";
        return 1;
    }

    if (output.empty()) output = replace_ext(input, text ? ".wat" : html ? ".html" : ".wasm");
    bool ok;
    if (text) {
        ok = write_file(output, r.wat.data(), r.wat.size());
    } else if (html) {
        std::string in;
        read_file(replace_ext(input, ".in"), in);  // необов'язковий ввід для getchar
        std::string page = kcc::make_program_page(stem_of(input), source, r.wasm, r.wat, in);
        ok = write_file(output, page.data(), page.size());
    } else {
        ok = write_file(output, r.wasm.data(), r.wasm.size());
    }
    if (!ok) {
        std::cerr << "kcc: не можу записати " << output << "\n";
        return 1;
    }

    if (stats) {
        std::cerr << "арена: " << r.arena.bytes_used << " Б роздано з " << r.arena.bytes_reserved << " Б у "
                  << r.arena.chunks << " шматк., виділень " << r.arena.allocations << ", деструкторів "
                  << r.arena.destructors << "\n"
                  << "пул символів: пік " << r.symbols.peak << ", створено " << r.symbols.created << ", блоків "
                  << r.symbols.blocks << ", живих зараз " << r.symbols.live << "\n"
                  << "модуль: " << r.wasm.size() << " Б\n";
    }
    return 0;
}
