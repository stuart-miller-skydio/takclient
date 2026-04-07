set(CMAKE_CXX_STANDARD 17)
include(${CMAKE_SOURCE_DIR}/cmake/Protobuf.cmake)

add_library(takclient STATIC
    handler.cpp
    connectionBase.cpp
    connection.cpp
    multicastConnection.cpp
    sslServerConnection.cpp
    util.cpp
    ${PROTO_GENERATED_SOURCES}
)

# Third-party
target_link_libraries(takclient PUBLIC 
    OpenSSL::Crypto 
    OpenSSL::SSL 
    Threads::Threads 
    LibXml2::LibXml2
    protobuf::libprotobuf
)
target_include_directories(takclient PUBLIC
    ${CMAKE_SOURCE_DIR}/third_party/protobuf/src
    ${PROTO_GENERATED_DIR}
)