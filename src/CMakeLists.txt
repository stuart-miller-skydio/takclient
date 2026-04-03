find_package(OpenSSL REQUIRED)
find_package(Threads REQUIRED)

add_library(taktok STATIC
    handler.cpp
    connectionBase.cpp
    connection.cpp
    sslServerConnection.cpp
)

target_link_libraries(taktok PRIVATE OpenSSL::Crypto OpenSSL::SSL Threads::Threads)