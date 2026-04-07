cmake_minimum_required(VERSION 3.10)
set(CMAKE_CXX_STANDARD 17)

project(takclient_test)

# Third-party
find_package(OpenSSL REQUIRED)
find_package(Threads REQUIRED)
add_subdirectory(third_party)

set(CMAKE_COMPILE_WARNING_AS_ERROR ON)
add_compile_options(-Wall -Wextra -Werror -Wno-format-security)

# Source
add_executable(${PROJECT_NAME} 
    main.cpp
)

# takclient library
include_directories(src)
add_subdirectory(src)
target_link_libraries(${PROJECT_NAME} PRIVATE takclient)