cmake_minimum_required(VERSION 3.10)

project(taktok_test)

find_package(OpenSSL REQUIRED)

set(CMAKE_BUILD_TYPE Debug)
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -g")

include_directories(src)
add_executable(${PROJECT_NAME} main.cpp)

add_subdirectory(src)

target_link_libraries(${PROJECT_NAME} PRIVATE taktok OpenSSL::Crypto OpenSSL::SSL)