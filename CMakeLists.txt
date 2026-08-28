cmake_minimum_required(VERSION 3.20)
project(crytotrading VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Locate Homebrew's OpenSSL@3 on macOS
if(APPLE)
    execute_process(
        COMMAND brew --prefix openssl@3
        OUTPUT_VARIABLE BREW_OPENSSL_PREFIX
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET
    )
    if(BREW_OPENSSL_PREFIX)
        set(OPENSSL_ROOT_DIR "${BREW_OPENSSL_PREFIX}")
    endif()
endif()

find_package(OpenSSL REQUIRED)

add_executable(crytotrading
    src/main.cpp
    src/order_book.cpp
    src/gemini_parser.cpp
    src/websocket_client.cpp
    src/market_data_client.cpp
)

target_include_directories(crytotrading PRIVATE src)
target_link_libraries(crytotrading PRIVATE OpenSSL::SSL OpenSSL::Crypto)
target_compile_options(crytotrading PRIVATE -Wall -Wextra -Wpedantic -O2)
