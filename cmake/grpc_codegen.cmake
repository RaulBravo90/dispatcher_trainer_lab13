# grpc_codegen.cmake — protoc-генерация gRPC-кода в каталог сборки.
# Debian/Ubuntu не поставляют cmake-конфиги gRPC, поэтому pkg-config.

find_package(PkgConfig REQUIRED)
pkg_check_modules(GRPCPP REQUIRED IMPORTED_TARGET grpc++)
pkg_check_modules(GRPCPB REQUIRED IMPORTED_TARGET protobuf)
find_program(PROTOC_EXE protoc REQUIRED)
find_program(GRPC_CPP_PLUGIN_EXE grpc_cpp_plugin REQUIRED)

set(TRAINER_RPC_PROTO ${CMAKE_SOURCE_DIR}/schemas/trainer_service.proto)
set(GRPC_GEN_DIR ${CMAKE_BINARY_DIR}/generated/grpc)
file(MAKE_DIRECTORY ${GRPC_GEN_DIR})

set(GRPC_GEN_SRCS
    ${GRPC_GEN_DIR}/trainer_service.pb.cc
    ${GRPC_GEN_DIR}/trainer_service.grpc.pb.cc)

add_custom_command(
    OUTPUT ${GRPC_GEN_SRCS}
    COMMAND ${PROTOC_EXE}
    ARGS
        -I${CMAKE_SOURCE_DIR}/schemas
        --cpp_out=${GRPC_GEN_DIR}
        --grpc_out=${GRPC_GEN_DIR}
        --plugin=protoc-gen-grpc=${GRPC_CPP_PLUGIN_EXE}
        ${TRAINER_RPC_PROTO}
    DEPENDS ${TRAINER_RPC_PROTO}
    COMMENT "protoc: generating gRPC sources from trainer_service.proto")

add_library(trainer_grpc STATIC ${GRPC_GEN_SRCS})
target_include_directories(trainer_grpc PUBLIC ${GRPC_GEN_DIR})
target_link_libraries(trainer_grpc PUBLIC
    PkgConfig::GRPCPP
    PkgConfig::GRPCPB
    Threads::Threads)
