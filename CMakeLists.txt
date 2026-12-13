cmake_minimum_required(VERSION 3.16)
project(irrigation_controller_sim LANGUAGES CXX)

# C++11 keeps the code within reach of older embedded toolchains.
set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(MWC_WERROR     "Treat warnings as errors"                       ON)
option(MWC_SANITIZERS "Build with AddressSanitizer and UBSan (PC only)" OFF)

set(MWC_WARNINGS -Wall -Wextra -Wpedantic -Wshadow)
if(MWC_WERROR)
  list(APPEND MWC_WARNINGS -Werror)
endif()

# ---- controller core: the code that would run on the microcontroller --------
add_library(mwc_core STATIC
  firmware/src/controller.cpp
  firmware/src/comms.cpp
  firmware/src/settings.cpp
  firmware/src/site_defaults.cpp)
target_include_directories(mwc_core PUBLIC firmware/src)
target_compile_options(mwc_core PRIVATE ${MWC_WARNINGS})

if(MWC_SANITIZERS)
  set(MWC_SAN -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer)
  target_compile_options(mwc_core PUBLIC ${MWC_SAN})
  target_link_options(mwc_core PUBLIC ${MWC_SAN})
endif()

# ---- desktop simulator ----------------------------------------------------------
add_executable(mwc_sim firmware/sim/main.cpp)
target_include_directories(mwc_sim PRIVATE firmware/sim)
target_link_libraries(mwc_sim PRIVATE mwc_core)
target_compile_options(mwc_sim PRIVATE ${MWC_WARNINGS})

# ---- unit tests -----------------------------------------------------------------
enable_testing()
add_executable(unit_tests
  tests/test_main.cpp
  tests/test_scheduler.cpp
  tests/test_safety.cpp
  tests/test_settings.cpp
  tests/test_comms.cpp)
target_include_directories(unit_tests PRIVATE firmware/sim tests)
target_link_libraries(unit_tests PRIVATE mwc_core)
target_compile_options(unit_tests PRIVATE ${MWC_WARNINGS})
add_test(NAME unit_tests COMMAND unit_tests)

# End-to-end checks: scripted serial sessions must produce the recorded output.
foreach(session basic extended)
  add_test(NAME session_${session}
    COMMAND ${CMAKE_COMMAND}
      -DSIM=$<TARGET_FILE:mwc_sim>
      -DINPUT=${CMAKE_SOURCE_DIR}/tests/sessions/${session}.txt
      -DEXPECTED=${CMAKE_SOURCE_DIR}/tests/sessions/${session}.expected
      -P ${CMAKE_SOURCE_DIR}/tests/sessions/run_session.cmake)
endforeach()
