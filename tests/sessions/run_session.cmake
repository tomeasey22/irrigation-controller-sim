# Runs the simulator with a scripted session on stdin and compares stdout with
# the recorded output. Any change in behaviour shows up as a diff.
execute_process(
  COMMAND ${SIM}
  INPUT_FILE ${INPUT}
  OUTPUT_VARIABLE actual
  RESULT_VARIABLE rc)
if(NOT rc EQUAL 0)
  message(FATAL_ERROR "simulator exited with ${rc}")
endif()
file(READ ${EXPECTED} expected)
if(NOT actual STREQUAL expected)
  file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/session_actual.txt "${actual}")
  message(FATAL_ERROR "output differs from ${EXPECTED}; see session_actual.txt")
endif()
