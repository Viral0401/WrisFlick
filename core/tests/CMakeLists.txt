include(FetchContent)
FetchContent_Declare(googletest
  GIT_REPOSITORY https://github.com/google/googletest.git
  GIT_TAG        v1.17.0
  GIT_SHALLOW    TRUE)
set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

add_executable(wrisflick_tests
  api_test.cpp
  decoder_test.cpp
  decoder_table_test.cpp
  text_engine_test.cpp
  orientation_test.cpp
  gesture_engine_test.cpp
  session_test.cpp
)
target_link_libraries(wrisflick_tests PRIVATE wrisflick GTest::gtest_main wf_build_options)
# White-box tests of internal classes (decoder, engines) use the private headers.
target_include_directories(wrisflick_tests PRIVATE ${PROJECT_SOURCE_DIR}/src)
# Shared test data (traces, expected outputs, decoder table) at the repo root.
get_filename_component(WF_TESTDATA_DIR "${PROJECT_SOURCE_DIR}/../testdata" ABSOLUTE)
target_compile_definitions(wrisflick_tests PRIVATE WF_TESTDATA_DIR="${WF_TESTDATA_DIR}")

include(GoogleTest)
# List tests when ctest runs, not at build time: a broken test runtime (e.g. a
# sanitizer that fails to start) then fails the test step instead of the build.
gtest_discover_tests(wrisflick_tests DISCOVERY_MODE PRE_TEST DISCOVERY_TIMEOUT 30)

# A C program using the header: proves the API is valid C and links from C.
add_executable(wrisflick_c_api_check c_api_check.c)
target_link_libraries(wrisflick_c_api_check PRIVATE wrisflick wf_build_options)
# The library is C++ inside, so link with the C++ driver (pulls in libc++/libstdc++).
set_target_properties(wrisflick_c_api_check PROPERTIES LINKER_LANGUAGE CXX)
add_test(NAME CApi.HeaderCompilesAndLinksAsC COMMAND wrisflick_c_api_check)

# Replay tests: one per trace under testdata/traces. wf_replay runs the trace
# through the C API and run_replay.py compares the output with the Kotlin
# reference's expected file (same comparator and tolerance as everywhere else).
find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND)
  file(GLOB_RECURSE WF_TRACES CONFIGURE_DEPENDS "${WF_TESTDATA_DIR}/traces/*.trace.csv")
  foreach(trace IN LISTS WF_TRACES)
    get_filename_component(name "${trace}" NAME)
    string(REPLACE ".trace.csv" "" name "${name}")
    string(REPLACE ".trace.csv" ".expected.csv" expected "${trace}")
    # Full replay: every row computed by the C++ core.
    add_test(NAME Replay.${name}
      COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/run_replay.py
              --replay $<TARGET_FILE:wf_replay> --trace ${trace} --expected ${expected} --mode full)
    # Text engine alone (gesture rows from Kotlin): pins a failure to one engine.
    add_test(NAME TextReplay.${name}
      COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/run_replay.py
              --replay $<TARGET_FILE:wf_replay> --trace ${trace} --expected ${expected} --mode text)
  endforeach()
else()
  message(WARNING "Python 3 not found: replay tests are skipped")
endif()
