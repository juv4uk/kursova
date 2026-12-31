# Stage 1 (self/kcc.cpp, kcc мовою kcc): stage 0 збирає його у wasm, він
# компілює SRC, і програма мусить поводитися так само, як скомпільована stage 0.
# З CXX ще й рідна збірка stage 1 (g++) мусить дати ті самі байти .wasm.
# Рядок "// stage1-error: текст" у SRC: stage 1 має відмовити з цим текстом.
file(MAKE_DIRECTORY ${WORK})

execute_process(COMMAND ${KCC} ${STAGE1} -o ${WORK}/stage1.wasm RESULT_VARIABLE rc ERROR_VARIABLE err)
if(NOT rc EQUAL 0)
  message(FATAL_ERROR "stage 0 не скомпілював ${STAGE1}:\n${err}")
endif()

execute_process(COMMAND ${NODE} ${RUNNER} ${WORK}/stage1.wasm
  INPUT_FILE ${SRC} OUTPUT_FILE ${WORK}/prog.stage1.wasm RESULT_VARIABLE rc ERROR_VARIABLE err)

file(STRINGS ${SRC} expect_error REGEX "^// stage1-error: " ENCODING UTF-8)
if(expect_error)
  string(REGEX REPLACE "^// stage1-error: " "" expect_error "${expect_error}")
  file(READ ${WORK}/prog.stage1.wasm said)
  if(rc EQUAL 0)
    message(FATAL_ERROR "stage 1 мав відмовити, а скомпілював ${SRC}")
  endif()
  string(FIND "${said}" "${expect_error}" at)
  if(at EQUAL -1)
    message(FATAL_ERROR "очікував помилку \"${expect_error}\", а stage 1 сказав:\n${said}")
  endif()
  message(STATUS "OK: ${said}")
  return()
endif()

if(NOT rc EQUAL 0)
  file(READ ${WORK}/prog.stage1.wasm said)
  message(FATAL_ERROR "stage 1 не скомпілював ${SRC} (код ${rc}):\n${said}\n${err}")
endif()

execute_process(COMMAND ${KCC} ${SRC} -o ${WORK}/prog.stage0.wasm RESULT_VARIABLE rc ERROR_VARIABLE err)
if(NOT rc EQUAL 0)
  message(FATAL_ERROR "stage 0 не скомпілював ${SRC}:\n${err}")
endif()

string(REGEX REPLACE "\\.cpp$" ".in" input ${SRC})
if(NOT EXISTS ${input})
  file(WRITE ${WORK}/empty.in "")
  set(input ${WORK}/empty.in)
endif()
execute_process(COMMAND ${NODE} ${RUNNER} ${WORK}/prog.stage1.wasm INPUT_FILE ${input}
  RESULT_VARIABLE rc1 OUTPUT_VARIABLE out1 ERROR_VARIABLE err1)
execute_process(COMMAND ${NODE} ${RUNNER} ${WORK}/prog.stage0.wasm INPUT_FILE ${input}
  RESULT_VARIABLE rc0 OUTPUT_VARIABLE out0)
if(NOT "${rc1}" STREQUAL "${rc0}")
  message(FATAL_ERROR "код виходу: stage 1 — ${rc1}, stage 0 — ${rc0}\n${err1}")
endif()
if(NOT "${out1}" STREQUAL "${out0}")
  message(FATAL_ERROR "вивід різниться\n--- stage 1 ---\n${out1}\n--- stage 0 ---\n${out0}")
endif()

if(CXX)
  execute_process(COMMAND ${CXX} -std=c++17 -w ${STAGE1} -o ${WORK}/stage1-native
    RESULT_VARIABLE rc ERROR_VARIABLE err)
  if(NOT rc EQUAL 0)
    message(FATAL_ERROR "g++ не зібрав ${STAGE1}:\n${err}")
  endif()
  execute_process(COMMAND ${WORK}/stage1-native INPUT_FILE ${SRC} OUTPUT_FILE ${WORK}/prog.native.wasm
    RESULT_VARIABLE rc)
  execute_process(COMMAND ${CMAKE_COMMAND} -E compare_files ${WORK}/prog.stage1.wasm ${WORK}/prog.native.wasm
    RESULT_VARIABLE same)
  if(NOT rc EQUAL 0 OR NOT same EQUAL 0)
    message(FATAL_ERROR "stage 1 у wasm і рідний stage 1 дали різні .wasm")
  endif()
endif()
message(STATUS "OK: код ${rc1}")
