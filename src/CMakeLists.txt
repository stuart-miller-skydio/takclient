find_package(OpenSSL REQUIRED)
find_package(Threads REQUIRED)

add_library(takclient STATIC
    handler.cpp
    connectionBase.cpp
    connection.cpp
    sslServerConnection.cpp
    util.cpp
)

target_link_libraries(takclient PRIVATE OpenSSL::Crypto OpenSSL::SSL Threads::Threads LibXml2::LibXml2)