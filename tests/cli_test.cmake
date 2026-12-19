if(NOT DEFINED GMP_REPL_EXE OR NOT DEFINED WORK_DIR)
  message(FATAL_ERROR "GMP_REPL_EXE and WORK_DIR must be defined")
endif()

# --- Successful batch pipeline -------------------------------------------------
set(input_ok ":mode rat\nx = 1/3 + 1/6\nx\n:vars\n:prec 40\n:mode float\nsqrt(2)\n:time\n1 + 2\n:time\n:quit\n:mode rat\n999\n")
file(WRITE "${WORK_DIR}/cli_ok.in" "${input_ok}")

execute_process(
  COMMAND "${GMP_REPL_EXE}"
  INPUT_FILE "${WORK_DIR}/cli_ok.in"
  OUTPUT_VARIABLE output_ok
  ERROR_VARIABLE error_ok
  RESULT_VARIABLE result_ok
)

if(NOT result_ok STREQUAL "0")
  message(FATAL_ERROR "batch success case exited with '${result_ok}'\nstdout:\n${output_ok}\nstderr:\n${error_ok}")
endif()
if(NOT error_ok STREQUAL "")
  message(FATAL_ERROR "batch success case wrote to stderr:\n${error_ok}")
endif()

string(REGEX REPLACE "3  \\([0-9]+\\.[0-9]+ ms\\)" "3  (<time> ms)" normalized_ok "${output_ok}")
set(expected_ok "1/2\n1/2\nans = 1/2\nx = 1/2\n1.41421356237309504880168872420969807857\ntiming: on\n3  (<time> ms)\ntiming: off\n")
if(NOT normalized_ok STREQUAL "${expected_ok}")
  message(FATAL_ERROR "unexpected batch stdout:\n${normalized_ok}\nexpected:\n${expected_ok}")
endif()

# --- Error recovery: a bad line must not stop later lines ----------------------
set(input_errors "1/0\n2 + 3\n:mode rat\n1/3 + 1/6\n:del missing\n:vars\n")
file(WRITE "${WORK_DIR}/cli_errors.in" "${input_errors}")

execute_process(
  COMMAND "${GMP_REPL_EXE}"
  INPUT_FILE "${WORK_DIR}/cli_errors.in"
  OUTPUT_VARIABLE output_errors
  ERROR_VARIABLE error_errors
  RESULT_VARIABLE result_errors
)

if(NOT result_errors STREQUAL "1")
  message(FATAL_ERROR "batch error case should exit with 1, got '${result_errors}'\nstdout:\n${output_errors}\nstderr:\n${error_errors}")
endif()

set(expected_errors "5\n1/2\nans = 1/2\n")
if(NOT output_errors STREQUAL "${expected_errors}")
  message(FATAL_ERROR "unexpected stdout after errors:\n${output_errors}\nexpected:\n${expected_errors}")
endif()

string(FIND "${error_errors}" "division by zero" position_divide)
if(position_divide EQUAL -1)
  message(FATAL_ERROR "missing division-by-zero error:\n${error_errors}")
endif()
string(FIND "${error_errors}" "no such variable: missing" position_missing)
if(position_missing EQUAL -1)
  message(FATAL_ERROR "missing :del error:\n${error_errors}")
endif()

message(STATUS "gmp_repl CLI batch checks passed")
