#include "diag.hpp"

#ifdef KCC_NO_EXCEPTIONS
extern "C" [[noreturn]] void kcc_fail(int line, int col, const char* msg, unsigned long len)
    __attribute__((import_module("env"), import_name("kcc_fail")));
#endif

namespace kcc {

void fail(SrcLoc loc, const std::string& msg) {
#ifdef KCC_NO_EXCEPTIONS
    kcc_fail(loc.line, loc.col, msg.data(), msg.size());
#else
    throw CompileError(loc, msg);
#endif
}

}  // namespace kcc
