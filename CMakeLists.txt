cmake_minimum_required(VERSION 3.20)
project(berkelium_chess CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

option(BERKELIUM_NATIVE "Build with -march=native (fastest here, not portable)" ON)
option(BERKELIUM_AVX512 "Force AVX-512 code paths" OFF)

add_library(berkelium_core src/bitboard.cpp src/zobrist.cpp src/position.cpp src/movegen.cpp
            src/evaluate.cpp src/tt.cpp src/search.cpp)
target_include_directories(berkelium_core PUBLIC src)
target_compile_options(berkelium_core PRIVATE -Wall -Wextra -Wshadow)
if(CMAKE_BUILD_TYPE STREQUAL "Release")
  target_compile_options(berkelium_core PRIVATE -O3 -DNDEBUG)
endif()
if(BERKELIUM_NATIVE AND CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64")
  target_compile_options(berkelium_core PUBLIC -march=native)
elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64")
  # Portable baseline for the Hugging Face Space image: AVX2 + BMI2.
  target_compile_options(berkelium_core PUBLIC -mavx2 -mbmi -mbmi2 -mpopcnt)
endif()
if(BERKELIUM_AVX512)
  target_compile_options(berkelium_core PUBLIC -mavx512f -mavx512bw -mavx512vnni)
  target_compile_definitions(berkelium_core PUBLIC BERKELIUM_AVX512=1)
endif()
find_package(Threads REQUIRED)
target_link_libraries(berkelium_core PUBLIC Threads::Threads)

add_executable(berkelium src/main.cpp src/uci.cpp)
target_link_libraries(berkelium PRIVATE berkelium_core)
target_compile_options(berkelium PRIVATE -Wall -Wextra -Wshadow)

enable_testing()
add_executable(test_bitboard tests/test_bitboard.cpp)
target_link_libraries(test_bitboard PRIVATE berkelium_core)
add_test(NAME bitboard COMMAND test_bitboard)

add_executable(test_perft tests/test_perft.cpp)
target_link_libraries(test_perft PRIVATE berkelium_core)
add_test(NAME perft COMMAND test_perft)

add_executable(test_search tests/test_search.cpp)
target_link_libraries(test_search PRIVATE berkelium_core)
add_test(NAME search COMMAND test_search)
