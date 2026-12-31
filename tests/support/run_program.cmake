# Компілює SRC через kcc у .wasm і запускає під node; ту саму програму збирає
# системним C++ компілятором. Вивід і код виходу мають збігтися.
file(MAKE_DIRECTORY ${WORK})

execute_process(COMMAND ${KCC} ${SRC} -o ${WORK}/prog.wasm
  RESULT_VARIABLE rc ERROR_VARIABLE err)
if(NOT rc EQUAL 0)
  message(FATAL_ERROR "kcc не скомпілював ${SRC}:\n${err}")
endif()

execute_process(COMMAND ${CXX} -std=c++17 -w ${SRC} ${RUNTIME} -o ${WORK}/native
  RESULT_VARIABLE rc ERROR_VARIABLE err)
if(NOT rc EQUAL 0)
  message(FATAL_ERROR "еталонний компілятор не зібрав ${SRC}:\n${err}")
endif()

# Ввід для getchar: файл з тим самим ім'ям і розширенням .in поруч із програмою.
string(REGEX REPLACE "\\.cpp$" ".in" input ${SRC})
if(NOT EXISTS ${input})
  file(WRITE ${WORK}/empty.in "")
  set(input ${WORK}/empty.in)
endif()

execute_process(COMMAND ${NODE} ${RUNNER} ${WORK}/prog.wasm INPUT_FILE ${input}
  RESULT_VARIABLE wasm_rc OUTPUT_VARIABLE wasm_out ERROR_VARIABLE wasm_err)
execute_process(COMMAND ${WORK}/native INPUT_FILE ${input}
  RESULT_VARIABLE native_rc OUTPUT_VARIABLE native_out)

if(NOT "${wasm_rc}" STREQUAL "${native_rc}")
  message(FATAL_ERROR "код виходу: wasm=${wasm_rc}, еталон=${native_rc}\n${wasm_err}")
endif()
if(NOT "${wasm_out}" STREQUAL "${native_out}")
  message(FATAL_ERROR "вивід різниться\n--- wasm ---\n${wasm_out}\n--- еталон ---\n${native_out}")
endif()
message(STATUS "OK: код ${wasm_rc}")
