cmake_minimum_required(VERSION 3.16)
project(kursova LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(KURSOVA_SANITIZE "Build with AddressSanitizer and UBSan" OFF)
option(KCC_BROWSER "Зібрати сам kcc у wasm32 і сторінку з компілятором для браузера" ON)

if(MSVC)
  add_compile_options(/W4 /utf-8)
else()
  add_compile_options(-Wall -Wextra -Wpedantic)
  if(KURSOVA_SANITIZE)
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
  endif()
endif()

# ---- бібліотека: усе з src/, крім драйверів, щоб тести її теж бачили ----
file(GLOB KURSOVA_LIB_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/src/*.cpp)
list(REMOVE_ITEM KURSOVA_LIB_SOURCES
  ${CMAKE_SOURCE_DIR}/src/main.cpp
  ${CMAKE_SOURCE_DIR}/src/kcc_main.cpp)
add_library(kursova_lib STATIC ${KURSOVA_LIB_SOURCES})
target_include_directories(kursova_lib PUBLIC ${CMAKE_SOURCE_DIR}/src)

# приклад до теми №29
add_executable(kursova ${CMAKE_SOURCE_DIR}/src/main.cpp)
target_link_libraries(kursova PRIVATE kursova_lib)

# компілятор kcc: підмножина C++ -> WebAssembly
add_executable(kcc ${CMAKE_SOURCE_DIR}/src/kcc_main.cpp)
target_link_libraries(kcc PRIVATE kursova_lib)

# Stage 0 збирає компілятор Stage 1 мовою kcc у самостійний WebAssembly-модуль.
set(KCC_STAGE1_WASM ${CMAKE_BINARY_DIR}/kcc-stage1.wasm)
add_custom_command(
  OUTPUT ${KCC_STAGE1_WASM}
  COMMAND $<TARGET_FILE:kcc> ${CMAKE_SOURCE_DIR}/self/kcc.cpp -o ${KCC_STAGE1_WASM}
  DEPENDS kcc ${CMAKE_SOURCE_DIR}/self/kcc.cpp
  COMMENT "Зібрати компілятор Stage 1 засобами Stage 0"
  VERBATIM)
add_custom_target(kcc-stage1 DEPENDS ${KCC_STAGE1_WASM})

# те, що потрібно компілятору в збірці під wasm32 (без драйвера й сторінок)
set(KCC_CORE_SOURCES
  src/arena.cpp
  src/chunk_arena.cpp
  src/diag.cpp
  src/lexer.cpp
  src/symtab.cpp
  src/parser.cpp
  src/prelude.cpp
  src/types.cpp
  src/wasm_backend.cpp
  src/compiler.cpp
)
file(GLOB KCC_EXAMPLES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/examples/*.cpp)
# pointers.cpp — перший у списку прикладів компілятора в браузері, бо це тема курсової
list(REMOVE_ITEM KCC_EXAMPLES ${CMAKE_SOURCE_DIR}/examples/pointers.cpp)
list(PREPEND KCC_EXAMPLES ${CMAKE_SOURCE_DIR}/examples/pointers.cpp)
# ввід для getchar до прикладів: examples/<ім'я>.in
file(GLOB KCC_INPUTS CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/examples/*.in)
# типові помилки: для сторінок і компілятора в браузері, але не для звірки з еталоном
file(GLOB KCC_MISTAKES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/examples/mistakes/*.cpp)

# ---- сторінки з окремими програмами: build/pages/<приклад>.html ----
set(KCC_PAGES)
foreach(ex ${KCC_EXAMPLES} ${KCC_MISTAKES})
  get_filename_component(name ${ex} NAME_WE)
  set(page ${CMAKE_BINARY_DIR}/pages/${name}.html)
  add_custom_command(OUTPUT ${page}
    COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_BINARY_DIR}/pages
    COMMAND kcc ${ex} --html -o ${page}
    DEPENDS kcc ${ex} ${KCC_INPUTS}
    COMMENT "Сторінка ${name}.html")
  list(APPEND KCC_PAGES ${page})
endforeach()
add_custom_target(pages ALL DEPENDS ${KCC_PAGES})

# ---- компілятор у браузері: сам kcc, зібраний у wasm32, усередині однієї HTML ----
if(KCC_BROWSER)
  find_program(KCC_WASM_CXX NAMES clang++-18 clang++)
  set(KCC_WASM_OK OFF)
  if(KCC_WASM_CXX)
    set(probe_dir ${CMAKE_BINARY_DIR}/wasm-probe)
    file(WRITE ${probe_dir}/probe.cpp "#include <string>\nint f(int n){ return (int)std::to_string(n).size(); }\n")
    execute_process(
      COMMAND ${KCC_WASM_CXX} --target=wasm32-wasi -fno-exceptions -c ${probe_dir}/probe.cpp -o ${probe_dir}/probe.o
      RESULT_VARIABLE probe_rc OUTPUT_QUIET ERROR_QUIET)
    if(probe_rc EQUAL 0)
      set(KCC_WASM_OK ON)
    endif()
  endif()

  if(KCC_WASM_OK)
    message(STATUS "kcc: компілятор у браузері ввімкнено (${KCC_WASM_CXX} --target=wasm32-wasi)")
    set(KCC_WASM_SOURCES ${KCC_CORE_SOURCES} src/wasm/wasm_api.cpp)
    list(TRANSFORM KCC_WASM_SOURCES PREPEND ${CMAKE_SOURCE_DIR}/)
    file(GLOB KCC_HEADERS CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/src/*.hpp)
    set(KCC_COMPILER_WASM ${CMAKE_BINARY_DIR}/kcc-compiler.wasm)
    add_custom_command(OUTPUT ${KCC_COMPILER_WASM}
      COMMAND ${KCC_WASM_CXX} --target=wasm32-wasi -std=c++17 -O2 -fno-exceptions
              -DKCC_NO_EXCEPTIONS -DNDEBUG -mexec-model=reactor
              -I${CMAKE_SOURCE_DIR}/src ${KCC_WASM_SOURCES}
              -Wl,--strip-all -o ${KCC_COMPILER_WASM}
      DEPENDS ${KCC_WASM_SOURCES} ${KCC_HEADERS}
      COMMENT "Збираю сам kcc у WebAssembly")
    # Рядок про збірку на сторінці; CI передає час збірки (UTC) і коміт.
    set(KCC_BUILD_INFO "" CACHE STRING "Час збірки й коміт, які показує kcc.html")
    set(KCC_BUILD_INFO_ARGS)
    if(KCC_BUILD_INFO)
      set(KCC_BUILD_INFO_ARGS --build-info "${KCC_BUILD_INFO}")
    endif()
    set(KCC_BROWSER_HTML ${CMAKE_BINARY_DIR}/kcc.html)
    add_custom_command(OUTPUT ${KCC_BROWSER_HTML}
      COMMAND kcc --browser-page ${KCC_BROWSER_HTML} --compiler-wasm ${KCC_COMPILER_WASM}
              ${KCC_BUILD_INFO_ARGS} ${KCC_EXAMPLES} ${KCC_MISTAKES}
      DEPENDS kcc ${KCC_COMPILER_WASM} ${KCC_EXAMPLES} ${KCC_MISTAKES} ${KCC_INPUTS}
      COMMENT "Компілятор у браузері: kcc.html"
      VERBATIM)
    add_custom_target(browser_compiler ALL DEPENDS ${KCC_BROWSER_HTML})
  else()
    message(STATUS "kcc: компілятор у браузері вимкнено — немає clang з wasm32-wasi (wasi-libc, libc++ для wasm32)")
  endif()
endif()

# ---- тести ----
enable_testing()

# модульні тести: tests/*.cpp
file(GLOB KURSOVA_TESTS CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/tests/*.cpp)
foreach(test_src ${KURSOVA_TESTS})
  get_filename_component(test_name ${test_src} NAME_WE)
  add_executable(${test_name} ${test_src})
  target_link_libraries(${test_name} PRIVATE kursova_lib)
  add_test(NAME ${test_name} COMMAND ${test_name})
endforeach()

# помилки компіляції: tests/errors/*.cpp з рядком "// expect-error: ..."
file(GLOB KCC_ERROR_TESTS CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/tests/errors/*.cpp)
foreach(src ${KCC_ERROR_TESTS})
  get_filename_component(name ${src} NAME_WE)
  add_test(NAME error_${name}
    COMMAND ${CMAKE_COMMAND} -DKCC=$<TARGET_FILE:kcc> -DSRC=${src}
            -DWORK=${CMAKE_BINARY_DIR}/test-work/error_${name}
            -P ${CMAKE_SOURCE_DIR}/tests/support/run_error.cmake)
endforeach()

# програми: kcc -> .wasm -> node, а еталон — та сама програма через системний C++
# (еталон збираємо в стилі gcc/clang, тож під MSVC ці тести пропускаємо)
find_program(NODE_EXECUTABLE NAMES node nodejs)
file(GLOB KCC_PROGRAM_TESTS CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/tests/programs/*.cpp)
if(NODE_EXECUTABLE)
  if(MSVC)
    set(KCC_ORACLE_PROGRAMS)
  else()
    set(KCC_ORACLE_PROGRAMS ${KCC_EXAMPLES} ${KCC_PROGRAM_TESTS})
  endif()
  foreach(src ${KCC_ORACLE_PROGRAMS})
    get_filename_component(name ${src} NAME_WE)
    add_test(NAME program_${name}
      COMMAND ${CMAKE_COMMAND} -DKCC=$<TARGET_FILE:kcc> -DNODE=${NODE_EXECUTABLE}
              -DCXX=${CMAKE_CXX_COMPILER} -DSRC=${src}
              -DRUNTIME=${CMAKE_SOURCE_DIR}/tests/support/native_runtime.cpp
              -DRUNNER=${CMAKE_SOURCE_DIR}/tests/support/run_wasm.mjs
              -DWORK=${CMAKE_BINARY_DIR}/test-work/program_${name}
              -P ${CMAKE_SOURCE_DIR}/tests/support/run_program.cmake)
  endforeach()
  # помилки часу виконання: tests/runtime/*.cpp з рядком "// expect-stderr: ..."
  file(GLOB KCC_RUNTIME_TESTS CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/tests/runtime/*.cpp)
  foreach(src ${KCC_RUNTIME_TESTS})
    get_filename_component(name ${src} NAME_WE)
    add_test(NAME runtime_${name}
      COMMAND ${CMAKE_COMMAND} -DKCC=$<TARGET_FILE:kcc> -DNODE=${NODE_EXECUTABLE} -DSRC=${src}
              -DRUNNER=${CMAKE_SOURCE_DIR}/tests/support/run_wasm.mjs
              -DWORK=${CMAKE_BINARY_DIR}/test-work/runtime_${name}
              -P ${CMAKE_SOURCE_DIR}/tests/support/run_runtime.cmake)
  endforeach()

  # Stage 1: лише цільові регресійні тести можливостей, потрібних для self/kcc.cpp.
  # Демонстраційні програми не є критерієм самозбірки й не компілюються Stage 1.
  set(KCC_STAGE1 ${CMAKE_SOURCE_DIR}/self/kcc.cpp)
  if(MSVC)
    set(KCC_STAGE1_CXX "")
  else()
    set(KCC_STAGE1_CXX ${CMAKE_CXX_COMPILER})
  endif()
  file(GLOB KCC_STAGE1_TESTS CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/tests/stage1/*.cpp)
  foreach(src ${KCC_STAGE1_TESTS})
    get_filename_component(name ${src} NAME_WE)
    add_test(NAME stage1_${name}
      COMMAND ${CMAKE_COMMAND} -DKCC=$<TARGET_FILE:kcc> -DNODE=${NODE_EXECUTABLE}
              -DCXX=${KCC_STAGE1_CXX} -DSRC=${src} -DSTAGE1=${KCC_STAGE1}
              -DRUNNER=${CMAKE_SOURCE_DIR}/tests/support/run_wasm.mjs
              -DWORK=${CMAKE_BINARY_DIR}/test-work/stage1_${name}
              -P ${CMAKE_SOURCE_DIR}/tests/support/run_stage1.cmake)
  endforeach()

  # Міра самозбірки: до якого рядка self/kcc.cpp Stage 1 доходить без відмови.
  # Число в tests/stage1-self-progress.txt може лише зростати (ратчет).
  add_test(NAME stage1_self_progress
    COMMAND ${NODE_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/support/check_self_progress.mjs
            $<TARGET_FILE:kcc> ${KCC_STAGE1} ${CMAKE_SOURCE_DIR}/tests/stage1-self-progress.txt
            ${CMAKE_SOURCE_DIR}/tests/support/run_wasm.mjs)

  # Ланцюг самозбірки Stage 0 -> 1 -> 2 -> 3: поки Stage 1 не приймає весь
  # self/kcc.cpp, тест друкує SELF-COMPILE-NOT-YET і не падає; далі вимагає
  # Stage 2 == Stage 3 байт у байт.
  add_test(NAME self_compile_chain
    COMMAND ${NODE_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/support/check_self_compile.mjs
            $<TARGET_FILE:kcc> ${KCC_STAGE1} ${CMAKE_SOURCE_DIR}/tests/support/run_wasm.mjs
            ${CMAKE_SOURCE_DIR}/examples/hello.cpp
            ${CMAKE_SOURCE_DIR}/tests/stage1)

  # JS самих сторінок під node з підробкою DOM
  set(KCC_CHECK_PAGE ${CMAKE_SOURCE_DIR}/tests/support/check_page.mjs)
  if(EXISTS ${CMAKE_SOURCE_DIR}/examples/primes.cpp)
    add_test(NAME page_primes
      COMMAND ${NODE_EXECUTABLE} ${KCC_CHECK_PAGE} ${CMAKE_BINARY_DIR}/pages/primes.html "main повернула 25")
    # приклад з вводом: сторінка бере examples/lexer.in і віддає його getchar
    add_test(NAME page_lexer
      COMMAND ${NODE_EXECUTABLE} ${KCC_CHECK_PAGE} ${CMAKE_BINARY_DIR}/pages/lexer.html "токенів: 67")
  endif()
  if(KCC_BROWSER AND KCC_WASM_OK)
    add_test(NAME page_browser_run
      COMMAND ${NODE_EXECUTABLE} ${KCC_CHECK_PAGE} ${KCC_BROWSER_HTML} "66\nmain повернула 7"
              "extern \"C\" void print_i32(int v);\nint main() { int s = 0; for (int i = 0; i < 4; ++i) s += i; print_i32(s * 11); return s + 1; }")
    add_test(NAME page_browser_stdin
      COMMAND ${NODE_EXECUTABLE} ${KCC_CHECK_PAGE} ${KCC_BROWSER_HTML} "KCC!\nmain повернула 4" --worker --stdin "kcc!"
              "extern \"C\" int getchar();\nextern \"C\" int putchar(int c);\nint main() { int n = 0; for (int c = getchar(); c != -1; c = getchar()) { putchar(c >= 'a' && c <= 'z' ? c - 32 : c); ++n; } return n; }")
    add_test(NAME page_browser_heap
      COMMAND ${NODE_EXECUTABLE} ${KCC_CHECK_PAGE} ${KCC_BROWSER_HTML} "не звільнено 1 блоків (16 Б) — витік пам'яті"
              "int main() { int* p = new int[3]; p[0] = 1; int* q = new int(2); delete q; return p[0]; }")
    add_test(NAME page_browser_double_delete
      COMMAND ${NODE_EXECUTABLE} ${KCC_CHECK_PAGE} ${KCC_BROWSER_HTML} "Помилка виконання: подвійне звільнення"
              "int main() { int* p = new int(1); delete p; delete p; return 0; }")
    add_test(NAME page_browser_worker
      COMMAND ${NODE_EXECUTABLE} ${KCC_CHECK_PAGE} ${KCC_BROWSER_HTML} "66\nmain повернула 7"
              "extern \"C\" void print_i32(int v);\nint main() { int s = 0; for (int i = 0; i < 4; ++i) s += i; print_i32(s * 11); return s + 1; }"
              --worker)
    add_test(NAME page_browser_worker_timeout
      COMMAND ${NODE_EXECUTABLE} ${KCC_CHECK_PAGE} ${KCC_BROWSER_HTML} "Зупинено: програма працювала довше 0.3 с"
              "int main() { int i = 0; while (true) { i++; } return i; }" --worker 300)
    add_test(NAME page_browser_error
      COMMAND ${NODE_EXECUTABLE} ${KCC_CHECK_PAGE} ${KCC_BROWSER_HTML} "Рядок 1, колонка 21: 'y' не оголошено"
              "int main() { return y; }")
    # kcc, зібраний у wasm, має давати байт-у-байт той самий модуль, що й рідний
    add_test(NAME browser_compiler
      COMMAND ${NODE_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/support/check_browser_compiler.mjs
              ${KCC_COMPILER_WASM} $<TARGET_FILE:kcc> ${CMAKE_BINARY_DIR}/test-work/browser_compiler
              ${KCC_EXAMPLES} ${KCC_MISTAKES} ${KCC_PROGRAM_TESTS} ${KCC_ERROR_TESTS} ${KCC_RUNTIME_TESTS})
  endif()
else()
  message(STATUS "kcc: node не знайдено — тести програм пропущено")
endif()
