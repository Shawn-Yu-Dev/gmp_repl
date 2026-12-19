# CMake generated Testfile for 
# Source directory: /home/shawn/Projects/CC++/gmp_repl
# Build directory: /home/shawn/Projects/CC++/gmp_repl/build
# 
# This file includes the relevant testing commands required for 
# testing this directory and lists subdirectories to be tested as well.
add_test("lexer" "/home/shawn/Projects/CC++/gmp_repl/build/gmp_repl_tests" "lexer")
set_tests_properties("lexer" PROPERTIES  _CMAKE_TEST_BUILD_DEPENDS "/home/shawn/Projects/CC++/gmp_repl/build/gmp_repl_tests" _BACKTRACE_TRIPLES "/home/shawn/Projects/CC++/gmp_repl/CMakeLists.txt;103;add_test;/home/shawn/Projects/CC++/gmp_repl/CMakeLists.txt;0;")
add_test("expr" "/home/shawn/Projects/CC++/gmp_repl/build/gmp_repl_tests" "expr")
set_tests_properties("expr" PROPERTIES  _CMAKE_TEST_BUILD_DEPENDS "/home/shawn/Projects/CC++/gmp_repl/build/gmp_repl_tests" _BACKTRACE_TRIPLES "/home/shawn/Projects/CC++/gmp_repl/CMakeLists.txt;104;add_test;/home/shawn/Projects/CC++/gmp_repl/CMakeLists.txt;0;")
add_test("math" "/home/shawn/Projects/CC++/gmp_repl/build/gmp_repl_tests" "math")
set_tests_properties("math" PROPERTIES  _CMAKE_TEST_BUILD_DEPENDS "/home/shawn/Projects/CC++/gmp_repl/build/gmp_repl_tests" _BACKTRACE_TRIPLES "/home/shawn/Projects/CC++/gmp_repl/CMakeLists.txt;105;add_test;/home/shawn/Projects/CC++/gmp_repl/CMakeLists.txt;0;")
add_test("cli_batch" "/usr/bin/cmake" "-DGMP_REPL_EXE=/home/shawn/Projects/CC++/gmp_repl/build/gmp_repl" "-DWORK_DIR=/home/shawn/Projects/CC++/gmp_repl/build" "-P" "/home/shawn/Projects/CC++/gmp_repl/tests/cli_test.cmake")
set_tests_properties("cli_batch" PROPERTIES  _CMAKE_TEST_BUILD_DEPENDS "/home/shawn/Projects/CC++/gmp_repl/build/gmp_repl" _BACKTRACE_TRIPLES "/home/shawn/Projects/CC++/gmp_repl/CMakeLists.txt;107;add_test;/home/shawn/Projects/CC++/gmp_repl/CMakeLists.txt;0;")
