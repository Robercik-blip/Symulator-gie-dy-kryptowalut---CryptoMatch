cmake_minimum_required(VERSION 3.16)
project(CryptoMatch VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(exchange_core
    src/order_book.cpp
)
target_include_directories(exchange_core PUBLIC include)

if(MSVC)
    target_compile_options(exchange_core PRIVATE /W4 /permissive-)
else()
    target_compile_options(exchange_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(cryptomatch src/main.cpp)
target_link_libraries(cryptomatch PRIVATE exchange_core)

enable_testing()
add_executable(exchange_tests tests/order_book_tests.cpp)
target_link_libraries(exchange_tests PRIVATE exchange_core)
add_test(NAME exchange_tests COMMAND exchange_tests)
