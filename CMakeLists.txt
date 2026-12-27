cmake_minimum_required(VERSION 3.22)
project(l4_proxy VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(ENABLE_SANITIZERS "Enable ASan and UBSan" ON)

if(ENABLE_SANITIZERS)
  add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
  add_link_options(-fsanitize=address,undefined)
endif()

find_package(Threads REQUIRED)

add_library(project_warnings INTERFACE)
target_compile_options(project_warnings INTERFACE
  -Wall -Wextra -Wpedantic -Werror
)

add_library(l4_core STATIC
  src/ring_buffer.cpp
)
target_include_directories(l4_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(l4_core PRIVATE project_warnings)

add_executable(l4_proxy src/main.cpp)
target_link_libraries(l4_proxy PRIVATE l4_core Threads::Threads project_warnings)

include(FetchContent)
FetchContent_Declare(
  googletest
  URL https://github.com/google/googletest/archive/refs/tags/v1.15.2.tar.gz
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(googletest)

enable_testing()
add_executable(l4_tests
  tests/test_unique_fd.cpp
  tests/test_ring_buffer.cpp
)
target_link_libraries(l4_tests PRIVATE l4_core GTest::gtest_main project_warnings)

include(GoogleTest)
gtest_discover_tests(l4_tests)
