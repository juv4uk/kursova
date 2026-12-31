# Програма має НЕ скомпілюватися, а повідомлення — містити текст з
# першого рядка файлу: "// expect-error: <текст>".
file(MAKE_DIRECTORY ${WORK})
file(STRINGS ${SRC} first LIMIT_COUNT 1 ENCODING UTF-8)
string(REGEX REPLACE "^// expect-error: *" "" expected "${first}")
if("${expected}" STREQUAL "${first}")
  message(FATAL_ERROR "у ${SRC} немає рядка // expect-error:")
endif()
execute_process(COMMAND ${KCC} ${SRC} -o ${WORK}/out.wasm
  RESULT_VARIABLE rc ERROR_VARIABLE err)
if(rc EQUAL 0)
  message(FATAL_ERROR "kcc мав відмовити, але скомпілював ${SRC}")
endif()
string(FIND "${err}" "${expected}" pos)
if(pos EQUAL -1)
  message(FATAL_ERROR "очікував '${expected}', а маємо:\n${err}")
endif()
message(STATUS "OK: ${err}")
