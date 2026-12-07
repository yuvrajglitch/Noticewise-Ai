cmake_minimum_required(VERSION 3.16)
project(noticewise_ai VERSION 2.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(OpenSSL REQUIRED)
find_package(ZLIB REQUIRED)
find_package(Threads REQUIRED)

add_library(noticewise_core STATIC
    src/config.cpp
    src/json.cpp
    src/models.cpp
    src/pdf_extractor.cpp
    src/gemini_service.cpp
    src/http_server.cpp
)
target_include_directories(noticewise_core PUBLIC include)
target_link_libraries(noticewise_core PUBLIC OpenSSL::SSL OpenSSL::Crypto ZLIB::ZLIB Threads::Threads)
target_compile_options(noticewise_core PRIVATE -Wall -Wextra -Wpedantic -Werror)

add_executable(noticewise-server src/main.cpp)
target_link_libraries(noticewise-server PRIVATE noticewise_core)

enable_testing()
add_executable(test_noticewise tests/test_noticewise.cpp)
target_link_libraries(test_noticewise PRIVATE noticewise_core)
add_test(NAME NoticeWiseCppTests COMMAND test_noticewise)
