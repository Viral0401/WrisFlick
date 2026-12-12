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
)
target_link_libraries(wrisflick_tests PRIVATE wrisflick GTest::gtest_main wf_build_options)

include(GoogleTest)
gtest_discover_tests(wrisflick_tests)
