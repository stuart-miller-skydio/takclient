find_package(OpenSSL REQUIRED)
find_package(Threads REQUIRED)

# set(CMAKE_CXX_STANDARD 17)
# set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(opencommo_lib STATIC
    commo.cpp
    connectionBase.cpp
    connection.cpp
    sslServerConnection.cpp
)

target_link_libraries(opencommo_lib PRIVATE OpenSSL::Crypto OpenSSL::SSL Threads::Threads)