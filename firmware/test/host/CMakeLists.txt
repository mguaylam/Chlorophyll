# Tests of everything that does not touch the hardware. Needs a C++ compiler, not ESP-IDF.
#   cmake -S firmware/test/host -B firmware/build/host -G Ninja
#   cmake --build firmware/build/host && ctest --test-dir firmware/build/host -j8 --output-on-failure
cmake_minimum_required(VERSION 3.25)
project(chlorophyll_host_tests CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_EXTENSIONS OFF)
add_compile_options(-Wall -Wextra -Werror)

option(SANITIZE "Stop on memory errors and undefined behaviour (on in GitHub Actions)" OFF)
if(SANITIZE)
    add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=all)
    add_link_options(-fsanitize=address,undefined)
endif()

include(FetchContent)
FetchContent_Declare(doctest URL https://github.com/doctest/doctest/archive/refs/tags/v2.4.12.tar.gz
    URL_HASH SHA256=73381c7aa4dee704bd935609668cf41880ea7f19fa0504a200e13b74999c2d70 SYSTEM)
FetchContent_Declare(ArduinoJson URL https://github.com/bblanchon/ArduinoJson/archive/refs/tags/v7.4.3.tar.gz
    URL_HASH SHA256=a2a8a277fc3cd0404499199bf1468682ea3688f354be0eaf6af8648366911257 SYSTEM)
FetchContent_MakeAvailable(doctest ArduinoJson)

enable_testing()
find_package(Python3 REQUIRED COMPONENTS Interpreter)

add_executable(dump_pins dump_pins.cpp)
target_include_directories(dump_pins PRIVATE ../../components/board/include)
add_test(NAME pins_match_pcb
         COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/check_pins.py $<TARGET_FILE:dump_pins>)

file(GLOB core_sources CONFIGURE_DEPENDS ../../components/core/src/*.cpp)
add_library(core STATIC ${core_sources})
target_include_directories(core PUBLIC ../../components/core/include)
target_link_libraries(core PRIVATE ArduinoJson)

file(GLOB test_sources CONFIGURE_DEPENDS test_*.cpp)
add_executable(core_tests main.cpp ${test_sources})
target_link_libraries(core_tests PRIVATE core doctest::doctest)
add_test(NAME core COMMAND core_tests)
