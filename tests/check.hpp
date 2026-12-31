// Мінімальний каркас для модульних тестів (без сторонніх бібліотек).
#pragma once

#include <cstdio>

inline int g_check_failures = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            std::fprintf(stderr, "%s:%d: не виконано: %s\n", __FILE__, __LINE__, #cond); \
            ++g_check_failures;                                                  \
        }                                                                        \
    } while (0)

inline int check_report(const char* name) {
    if (g_check_failures) {
        std::fprintf(stderr, "%s: %d перевірок не пройшли\n", name, g_check_failures);
        return 1;
    }
    std::printf("%s: усе гаразд\n", name);
    return 0;
}
