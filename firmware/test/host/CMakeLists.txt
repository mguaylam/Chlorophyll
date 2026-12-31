# Tests of everything that does not touch the hardware. Needs a C++ compiler, not ESP-IDF.
#   cmake -S firmware/test/host -B firmware/build/host -G Ninja
#   cmake --build firmware/build/host && ctest --test-dir firmware/build/host -j8 --output-on-failure
cmake_minimum_required(VERSION 3.22)
project(chlorophyll_host_tests CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_EXTENSIONS OFF)
add_compile_options(-Wall -Wextra -Werror)

option(SANITIZE "Stop on memory errors and undefined behaviour (on in GitHub Actions)" OFF)
if(SANITIZE)
    add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=all)
    add_link_options(-fsanitize=address,undefined)
endif()

enable_testing()
find_package(Python3 REQUIRED COMPONENTS Interpreter)

add_executable(dump_pins dump_pins.cpp)
target_include_directories(dump_pins PRIVATE ../../components/board/include)
add_test(NAME pins_match_pcb
         COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/check_pins.py $<TARGET_FILE:dump_pins>)
