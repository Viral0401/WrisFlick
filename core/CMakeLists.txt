cmake_minimum_required(VERSION 3.22)

# WrisFlick core: the shared gesture + text engine, behind a plain C API.
# Built standalone (tests, CI) or pulled into a platform build with
# add_subdirectory (Android NDK) or as a Swift package target (watchOS).
project(wrisflick VERSION 0.1.0 LANGUAGES C CXX)

option(WF_BUILD_TESTS "Build the GoogleTest suite and replay tests" ${PROJECT_IS_TOP_LEVEL})
option(WF_BUILD_TOOLS "Build developer tools (wf_replay)" ${PROJECT_IS_TOP_LEVEL})
option(WF_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)
set(WF_SANITIZE "" CACHE STRING "Sanitizers to enable, e.g. address,undefined")

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

# ---------------------------------------------------------------- options
# Applied to every target in this project via an interface library, so the
# library, tests and tools all build with identical flags.
add_library(wf_build_options INTERFACE)

if(NOT MSVC)
  target_compile_options(wf_build_options INTERFACE
    -Wall -Wextra -Wpedantic -Wshadow
    # Reproducible float math: never fuse a*b+c into one FMA instruction
    # (it rounds once instead of twice, so results differ from Kotlin/Swift
    # in the last bit), and never allow -ffast-math style reordering.
    -ffp-contract=off
    -fno-fast-math)
  if(WF_WARNINGS_AS_ERRORS)
    target_compile_options(wf_build_options INTERFACE -Werror)
  endif()
  if(WF_SANITIZE)
    target_compile_options(wf_build_options INTERFACE
      -fsanitize=${WF_SANITIZE} -fno-sanitize-recover=all -fno-omit-frame-pointer)
    target_link_options(wf_build_options INTERFACE -fsanitize=${WF_SANITIZE})
  endif()
endif()

# ---------------------------------------------------------------- library
add_library(wrisflick STATIC
  src/api.cpp
  src/decoder.cpp
  src/text_engine.cpp
  src/orientation.cpp
  src/gesture_engine.cpp
  src/session.cpp
)
add_library(wrisflick::wrisflick ALIAS wrisflick)

target_include_directories(wrisflick
  PUBLIC  ${CMAKE_CURRENT_SOURCE_DIR}/include
  PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(wrisflick PRIVATE wf_build_options)
# Callers link with the same sanitizer runtime when one is enabled.
if(WF_SANITIZE AND NOT MSVC)
  target_link_options(wrisflick INTERFACE -fsanitize=${WF_SANITIZE})
endif()

# ---------------------------------------------------------------- tools
if(WF_BUILD_TOOLS OR WF_BUILD_TESTS)
  add_executable(wf_replay tools/replay/wf_replay.cpp)
  target_link_libraries(wf_replay PRIVATE wrisflick wf_build_options)
  # Gesture engine alone, with config overrides: the tuning harness.
  add_executable(wf_detect tools/replay/wf_detect.cpp)
  target_link_libraries(wf_detect PRIVATE wrisflick wf_build_options)
endif()

# ---------------------------------------------------------------- tests
if(WF_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()
