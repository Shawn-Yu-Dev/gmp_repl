cmake_minimum_required(VERSION 3.20)

project(gmp_repl VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# ---------------------------------------------------------------------------
# Dependencies: GMP / GMPXX (gmpxx must precede gmp on the link line)
# ---------------------------------------------------------------------------
find_path(GMP_INCLUDE_DIR NAMES gmp.h REQUIRED)
find_library(GMPXX_LIBRARY NAMES gmpxx REQUIRED)
find_library(GMP_LIBRARY NAMES gmp REQUIRED)

option(GMP_REPL_WITH_READLINE "Use GNU readline when it is available" ON)

set(GMP_REPL_READLINE_FOUND OFF)
if(GMP_REPL_WITH_READLINE)
  find_path(READLINE_INCLUDE_DIR NAMES readline/readline.h)
  find_library(READLINE_LIBRARY NAMES readline)
  if(READLINE_INCLUDE_DIR AND READLINE_LIBRARY)
    include(CheckCXXSourceCompiles)
    include(CMakePushCheckState)
    cmake_push_check_state(RESET)
    set(CMAKE_REQUIRED_INCLUDES "${READLINE_INCLUDE_DIR}")
    set(CMAKE_REQUIRED_LIBRARIES "${READLINE_LIBRARY}")
    check_cxx_source_compiles([[
      #include <cstdio>
      #include <readline/readline.h>
      #include <readline/history.h>
      int main() {
        char line[] = "x";
        add_history(line);
        rl_attempted_completion_function = nullptr;
        return rl_completion_matches("", nullptr) == nullptr ? 0 : 0;
      }
    ]] GMP_REPL_READLINE_LINKS)
    cmake_pop_check_state()
    if(GMP_REPL_READLINE_LINKS)
      set(GMP_REPL_READLINE_FOUND ON)
    endif()
  endif()
endif()

# ---------------------------------------------------------------------------
# Core library
# ---------------------------------------------------------------------------
add_library(gmp_repl_core STATIC
  src/value.cpp
  src/lexer.cpp
  src/formatter.cpp
  src/builtins.cpp
  src/parser.cpp
  src/repl.cpp
)

target_include_directories(gmp_repl_core
  PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
    "${GMP_INCLUDE_DIR}"
)

# Link order matters for static GMP/GMPXX installations: gmpxx before gmp.
target_link_libraries(gmp_repl_core
  PUBLIC
    "${GMPXX_LIBRARY}"
    "${GMP_LIBRARY}"
)

if(GMP_REPL_READLINE_FOUND)
  target_include_directories(gmp_repl_core PRIVATE "${READLINE_INCLUDE_DIR}")
  target_compile_definitions(gmp_repl_core PRIVATE GMP_REPL_HAVE_READLINE=1)
  target_link_libraries(gmp_repl_core PUBLIC "${READLINE_LIBRARY}")
  message(STATUS "gmp_repl: GNU readline enabled (${READLINE_LIBRARY})")
else()
  message(STATUS "gmp_repl: GNU readline not found or disabled; using plain line input")
endif()

target_compile_options(gmp_repl_core PUBLIC -Wall -Wextra -Wpedantic)

# ---------------------------------------------------------------------------
# Executable
# ---------------------------------------------------------------------------
add_executable(gmp_repl src/main.cpp)
target_link_libraries(gmp_repl PRIVATE gmp_repl_core)

# ---------------------------------------------------------------------------
# Tests
# ---------------------------------------------------------------------------
include(CTest)

if(BUILD_TESTING)
  add_executable(gmp_repl_tests
    tests/test_main.cpp
    tests/test_lexer.cpp
    tests/test_expr.cpp
    tests/test_math.cpp
  )
  target_link_libraries(gmp_repl_tests PRIVATE gmp_repl_core)

  add_test(NAME lexer COMMAND gmp_repl_tests lexer)
  add_test(NAME expr COMMAND gmp_repl_tests expr)
  add_test(NAME math COMMAND gmp_repl_tests math)

  add_test(
    NAME cli_batch
    COMMAND "${CMAKE_COMMAND}"
      -DGMP_REPL_EXE=$<TARGET_FILE:gmp_repl>
      -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}
      -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/cli_test.cmake"
  )
endif()
