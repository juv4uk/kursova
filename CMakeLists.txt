cmake_minimum_required(VERSION 3.16)
project(kursova LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(KURSOVA_SANITIZE "Build with AddressSanitizer and UBSan" OFF)

if(MSVC)
  add_compile_options(/W4)
else()
  add_compile_options(-Wall -Wextra -Wpedantic)
  if(KURSOVA_SANITIZE)
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
  endif()
endif()

enable_testing()

# Усе з src/, крім main.cpp, іде в бібліотеку, щоб тести її теж бачили.
file(GLOB KURSOVA_LIB_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/src/*.cpp)
list(REMOVE_ITEM KURSOVA_LIB_SOURCES ${CMAKE_SOURCE_DIR}/src/main.cpp)
add_library(kursova_lib STATIC ${KURSOVA_LIB_SOURCES})
target_include_directories(kursova_lib PUBLIC ${CMAKE_SOURCE_DIR}/src)

add_executable(kursova ${CMAKE_SOURCE_DIR}/src/main.cpp)
target_link_libraries(kursova PRIVATE kursova_lib)

file(GLOB KURSOVA_TESTS CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/tests/*.cpp)
foreach(test_src ${KURSOVA_TESTS})
  get_filename_component(test_name ${test_src} NAME_WE)
  add_executable(${test_name} ${test_src})
  target_link_libraries(${test_name} PRIVATE kursova_lib)
  add_test(NAME ${test_name} COMMAND ${test_name})
endforeach()
