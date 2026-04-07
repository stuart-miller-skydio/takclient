# Protobuf compilation setup
set(PROTO_FILES
    ${CMAKE_SOURCE_DIR}/protobuf/contact.proto
    ${CMAKE_SOURCE_DIR}/protobuf/cotevent.proto
    ${CMAKE_SOURCE_DIR}/protobuf/detail.proto
    ${CMAKE_SOURCE_DIR}/protobuf/group.proto
    ${CMAKE_SOURCE_DIR}/protobuf/precisionlocation.proto
    ${CMAKE_SOURCE_DIR}/protobuf/status.proto
    ${CMAKE_SOURCE_DIR}/protobuf/takcontrol.proto
    ${CMAKE_SOURCE_DIR}/protobuf/takmessage.proto
    ${CMAKE_SOURCE_DIR}/protobuf/takv.proto
    ${CMAKE_SOURCE_DIR}/protobuf/track.proto
)

set(PROTO_GENERATED_DIR ${CMAKE_BINARY_DIR}/proto_generated)
file(MAKE_DIRECTORY ${PROTO_GENERATED_DIR})

foreach(PROTO_FILE ${PROTO_FILES})
    get_filename_component(PROTO_NAME ${PROTO_FILE} NAME_WE)
    list(APPEND PROTO_GENERATED_SOURCES ${PROTO_GENERATED_DIR}/${PROTO_NAME}.pb.cc)
    list(APPEND PROTO_GENERATED_HEADERS ${PROTO_GENERATED_DIR}/${PROTO_NAME}.pb.h)
    
    add_custom_command(
        OUTPUT ${PROTO_GENERATED_DIR}/${PROTO_NAME}.pb.cc ${PROTO_GENERATED_DIR}/${PROTO_NAME}.pb.h
        COMMAND ${CMAKE_BINARY_DIR}/third_party/protobuf/protoc
        ARGS --cpp_out=${PROTO_GENERATED_DIR}
             --proto_path=${CMAKE_SOURCE_DIR}/protobuf
             ${PROTO_FILE}
        DEPENDS ${PROTO_FILE} protoc
        COMMENT "Generating protobuf files for ${PROTO_NAME}"
    )
endforeach()
