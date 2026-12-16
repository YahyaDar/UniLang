cmake_minimum_required(VERSION 3.16)
project(unilang_compiler LANGUAGES CXX C)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Locate Flex (supports both win_flex on Windows and flex on POSIX)
find_program(FLEX_EXECUTABLE NAMES win_flex flex REQUIRED)
# Locate Bison (supports both win_bison on Windows and bison on POSIX)
find_program(BISON_EXECUTABLE NAMES win_bison bison REQUIRED)

# Resolve symlinks/WinGet shims so win_bison finds its sibling data/ directory
file(REAL_PATH "${FLEX_EXECUTABLE}" FLEX_EXECUTABLE)
file(REAL_PATH "${BISON_EXECUTABLE}" BISON_EXECUTABLE)

message(STATUS "Found Flex: ${FLEX_EXECUTABLE}")
message(STATUS "Found Bison: ${BISON_EXECUTABLE}")

set(GEN_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
file(MAKE_DIRECTORY "${GEN_DIR}")

set(BISON_SRC "${CMAKE_CURRENT_SOURCE_DIR}/src/parser/parser.y")
set(BISON_OUT_CPP "${GEN_DIR}/parser.tab.cpp")
set(BISON_OUT_HPP "${GEN_DIR}/parser.tab.hpp")

add_custom_command(
    OUTPUT "${BISON_OUT_CPP}" "${BISON_OUT_HPP}"
    COMMAND "${BISON_EXECUTABLE}" -d -o "${BISON_OUT_CPP}" --defines="${BISON_OUT_HPP}" "${BISON_SRC}"
    DEPENDS "${BISON_SRC}"
    COMMENT "Generating Bison parser from parser.y"
)

set(FLEX_SRC "${CMAKE_CURRENT_SOURCE_DIR}/src/lexer/lexer.l")
set(FLEX_OUT_CPP "${GEN_DIR}/lex.yy.cpp")

set(FLEX_FLAGS "")
if(WIN32)
    list(APPEND FLEX_FLAGS "--wincompat")
endif()

add_custom_command(
    OUTPUT "${FLEX_OUT_CPP}"
    COMMAND "${FLEX_EXECUTABLE}" ${FLEX_FLAGS} -o "${FLEX_OUT_CPP}" "${FLEX_SRC}"
    DEPENDS "${FLEX_SRC}" "${BISON_OUT_HPP}"
    COMMENT "Generating Flex lexer from lexer.l"
)

add_executable(unic
    src/main.cpp
    src/ast/ast.cpp
    src/semantic/semantic_analyzer.cpp
    src/ir/ir_generator.cpp
    src/optimizer/optimizer.cpp
    src/codegen/x86_64_codegen.cpp
    "${BISON_OUT_CPP}"
    "${FLEX_OUT_CPP}"
)

target_include_directories(unic PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${GEN_DIR}"
)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(unic PRIVATE -Wall -Wextra -Wno-unused-function -Wno-sign-compare)
endif()
