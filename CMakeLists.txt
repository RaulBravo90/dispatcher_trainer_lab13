cmake_minimum_required(VERSION 3.22)
project(dispatcher_trainer LANGUAGES CXX)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

enable_testing()

find_package(nlohmann_json 3.2 REQUIRED)

# --- Модуль 4, ЛР6: Protobuf ---
find_package(Protobuf REQUIRED)

# --- Модуль 4, ЛР7: gRPC ---
find_package(Threads REQUIRED)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/grpc_codegen.cmake)

# Генерация C++ из .proto при сборке
set(PROTO_GEN_DIR ${CMAKE_BINARY_DIR}/generated)
file(MAKE_DIRECTORY ${PROTO_GEN_DIR})
foreach(PROTO_FILE telemetry commands)
    add_custom_command(
        OUTPUT ${PROTO_GEN_DIR}/${PROTO_FILE}.pb.cc ${PROTO_GEN_DIR}/${PROTO_FILE}.pb.h
        COMMAND ${Protobuf_PROTOC_EXECUTABLE}
                --proto_path=${CMAKE_CURRENT_SOURCE_DIR}/schemas
                --cpp_out=${PROTO_GEN_DIR}
                ${CMAKE_CURRENT_SOURCE_DIR}/schemas/${PROTO_FILE}.proto
        DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/schemas/${PROTO_FILE}.proto
        COMMENT "protoc: ${PROTO_FILE}.proto")
endforeach()

add_library(trainer_proto STATIC
    ${PROTO_GEN_DIR}/telemetry.pb.cc
    ${PROTO_GEN_DIR}/commands.pb.cc)
target_include_directories(trainer_proto PUBLIC ${PROTO_GEN_DIR})
target_link_libraries(trainer_proto PUBLIC protobuf::libprotobuf)


# Библиотека с логикой диспетчера роботизированной линии
add_library(simulator_core
    src/model/DispatcherModel.cpp
    src/model/Robot.cpp
    src/model/SafetyZone.cpp
    src/model/RobotPath.cpp
    src/model/Alarm.cpp
    src/model/ARRobotHint.cpp
    src/SimulatorCore.cpp
    src/EventLog.cpp
    src/visual/ConsoleVisualRenderer.cpp
    src/DomainService.cpp
    src/DispatchUnit.cpp
    src/TrainerService.cpp

)

target_include_directories(simulator_core
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_compile_features(simulator_core PUBLIC cxx_std_20)

target_compile_options(simulator_core
    PRIVATE
        -Wall
        -Wextra
        -Wpedantic
)

# Консольное приложение с меню
add_executable(simulator_app
    src/main.cpp
)

target_link_libraries(simulator_app
    PRIVATE
        simulator_core
)

target_compile_features(simulator_app PRIVATE cxx_std_20)

target_compile_options(simulator_app
    PRIVATE
        -Wall
        -Wextra
        -Wpedantic
)

# Тесты правил и шаблонов
add_executable(test_template_rules
    tests/test_template_rules.cpp
)

target_include_directories(test_template_rules
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_compile_features(test_template_rules PRIVATE cxx_std_20)

target_compile_options(test_template_rules
    PRIVATE
        -Wall
        -Wextra
        -Wpedantic
)

add_test(
    NAME template_rules
    COMMAND test_template_rules
)

# Тесты основной логики диспетчера
add_executable(test_core
    tests/test_core.cpp
)

target_link_libraries(test_core
    PRIVATE
        simulator_core
)

target_compile_features(test_core PRIVATE cxx_std_20)

target_compile_options(test_core
    PRIVATE
        -Wall
        -Wextra
        -Wpedantic
)

add_test(NAME core_tests COMMAND test_core)

option(ENABLE_SANITIZERS "Enable AddressSanitizer and UndefinedBehaviorSanitizer" OFF)

if(ENABLE_SANITIZERS AND CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    set(SANITIZER_COMPILE_FLAGS
        -fsanitize=address,undefined
        -fno-omit-frame-pointer
        -g
    )

    set(SANITIZER_LINK_FLAGS
        -fsanitize=address,undefined
    )

    foreach(target simulator_core simulator_app test_template_rules test_core)
        target_compile_options(${target} PRIVATE ${SANITIZER_COMPILE_FLAGS})
        target_link_options(${target} PRIVATE ${SANITIZER_LINK_FLAGS})
    endforeach()
endif()
# --- Модуль 4, ЛР2: сетевой слой ---
add_library(net STATIC
    src/net/frame.cpp
    src/net/unique_fd.cpp
    src/net/protocol.cpp
    src/net/server.cpp
    src/net/udp_telemetry.cpp
    src/net/event_loop.cpp
    src/net/json_codec.cpp
    src/net/proto_codec.cpp
    src/net/payload_codec.cpp
)
target_include_directories(net PUBLIC include)
target_compile_features(net PUBLIC cxx_std_20)
target_compile_options(net PRIVATE -Wall -Wextra -Wpedantic)

target_link_libraries(net
    PUBLIC
        nlohmann_json::nlohmann_json
        trainer_proto
)

# --- Модуль 4, ЛР3: имена программ ---
add_executable(trainer_tcp_server src/server/tcp_server.cpp)
target_compile_features(trainer_tcp_server PRIVATE cxx_std_20)
target_compile_options(trainer_tcp_server PRIVATE -Wall -Wextra -Wpedantic)
target_link_libraries(trainer_tcp_server PRIVATE net simulator_core)


add_executable(trainer_tcp_client src/client/tcp_client.cpp)
target_compile_features(trainer_tcp_client PRIVATE cxx_std_20)
target_compile_options(trainer_tcp_client PRIVATE -Wall -Wextra -Wpedantic)
target_link_libraries(trainer_tcp_client PRIVATE net)

# --- Модуль 4, ЛР7: gRPC-сервер ---
add_executable(trainer_rpc_server src/rpc/grpc_server.cpp)
target_link_libraries(trainer_rpc_server PRIVATE net simulator_core trainer_grpc)

add_executable(trainer_rpc_client src/rpc/grpc_client.cpp)
target_link_libraries(trainer_rpc_client PRIVATE trainer_grpc)

add_executable(frame_tests tests/frame_tests.cpp)
target_compile_features(frame_tests PRIVATE cxx_std_20)
target_link_libraries(frame_tests PRIVATE net)
add_test(NAME frame_tests COMMAND frame_tests)

add_executable(protocol_tests tests/protocol_tests.cpp)
target_compile_features(protocol_tests PRIVATE cxx_std_20)
target_link_libraries(protocol_tests PRIVATE net)
add_test(NAME protocol_tests COMMAND protocol_tests)

add_executable(integration_tests tests/integration_tests.cpp)
target_compile_features(integration_tests PRIVATE cxx_std_20)
target_link_libraries(integration_tests PRIVATE net)
add_test(NAME integration_tests COMMAND integration_tests)

# --- Модуль 4, ЛР3: телеметрия UDP ---
add_executable(udp_telemetry_tests tests/udp_telemetry_tests.cpp)
target_compile_features(udp_telemetry_tests PRIVATE cxx_std_20)
target_compile_options(udp_telemetry_tests PRIVATE -Wall -Wextra -Wpedantic)
target_link_libraries(udp_telemetry_tests PRIVATE net)
add_test(NAME udp_telemetry_tests COMMAND udp_telemetry_tests)

# --- Модуль 4, ЛР3: UDP-приложения и транспортные тесты ---
add_executable(trainer_udp_sink src/udp/udp_sink.cpp)
target_compile_features(trainer_udp_sink PRIVATE cxx_std_20)
target_compile_options(trainer_udp_sink PRIVATE -Wall -Wextra -Wpedantic)
target_link_libraries(trainer_udp_sink PRIVATE net)

add_executable(trainer_udp_sensor src/udp/udp_sensor.cpp)
target_compile_features(trainer_udp_sensor PRIVATE cxx_std_20)
target_compile_options(trainer_udp_sensor PRIVATE -Wall -Wextra -Wpedantic)
target_link_libraries(trainer_udp_sensor PRIVATE net)

add_executable(transport_tests tests/transport_tests.cpp)
target_compile_features(transport_tests PRIVATE cxx_std_20)
target_link_libraries(transport_tests PRIVATE net)
add_test(NAME transport_tests COMMAND transport_tests)

# --- Модуль 4, ЛР3: тесты доменного сервиса ---
add_executable(domain_service_tests tests/domain_service_tests.cpp)
target_compile_features(domain_service_tests PRIVATE cxx_std_20)
target_compile_options(domain_service_tests PRIVATE -Wall -Wextra -Wpedantic)
target_link_libraries(domain_service_tests PRIVATE simulator_core)
add_test(NAME domain_service_tests COMMAND domain_service_tests)

# --- Модуль 4, ЛР4: тесты очереди соединений ---
add_executable(queue_tests tests/queue_tests.cpp)
target_compile_features(queue_tests PRIVATE cxx_std_20)
target_compile_options(queue_tests PRIVATE -Wall -Wextra -Wpedantic)
target_include_directories(queue_tests PRIVATE include)
add_test(NAME queue_tests COMMAND queue_tests)

# --- Модуль 4, ЛР4: конкурентные тесты сервиса ---
add_executable(concurrency_tests tests/concurrency_tests.cpp)
target_compile_features(concurrency_tests PRIVATE cxx_std_20)
target_compile_options(concurrency_tests PRIVATE -Wall -Wextra -Wpedantic)
target_include_directories(concurrency_tests PRIVATE include)
target_link_libraries(concurrency_tests PRIVATE simulator_core)
add_test(NAME concurrency_tests COMMAND concurrency_tests)

# --- Модуль 4, ЛР5: тесты событийного цикла ---
add_executable(event_loop_tests tests/event_loop_tests.cpp)
target_compile_features(event_loop_tests PRIVATE cxx_std_20)
target_compile_options(event_loop_tests PRIVATE -Wall -Wextra -Wpedantic)
target_link_libraries(event_loop_tests PRIVATE net)
add_test(NAME event_loop_tests COMMAND event_loop_tests)

# --- Модуль 4, ЛР6: тесты JSON-кодека ---
add_executable(json_codec_tests tests/json_codec_tests.cpp)
target_compile_features(json_codec_tests PRIVATE cxx_std_20)
target_compile_options(json_codec_tests PRIVATE -Wall -Wextra -Wpedantic)
target_link_libraries(json_codec_tests PRIVATE net)
add_test(NAME json_codec_tests COMMAND json_codec_tests)

# --- Модуль 4, ЛР6: тесты Protobuf-кодека ---
add_executable(proto_codec_tests tests/proto_codec_tests.cpp)
target_compile_features(proto_codec_tests PRIVATE cxx_std_20)
target_compile_options(proto_codec_tests PRIVATE -Wall -Wextra -Wpedantic)
target_link_libraries(proto_codec_tests PRIVATE net)
add_test(NAME proto_codec_tests COMMAND proto_codec_tests)

# --- Модуль 4, ЛР6: тесты перевода payload (JSON/Protobuf <-> канон) ---
add_executable(payload_codec_tests tests/payload_codec_tests.cpp)
target_compile_features(payload_codec_tests PRIVATE cxx_std_20)
target_compile_options(payload_codec_tests PRIVATE -Wall -Wextra -Wpedantic)
target_link_libraries(payload_codec_tests PRIVATE net)
add_test(NAME payload_codec_tests COMMAND payload_codec_tests)


add_executable(codec_bench ${CMAKE_SOURCE_DIR}/tools/codec_bench.cpp)
target_link_libraries(codec_bench PRIVATE net)
target_include_directories(codec_bench PRIVATE ${CMAKE_SOURCE_DIR}/include)

# ЛР8: машина состояний клиента (Шаг 3)
add_library(reliability STATIC src/reliability/client_state.cpp)
target_include_directories(reliability PUBLIC src)
target_link_libraries(trainer_tcp_client PRIVATE reliability)

add_executable(negative_client tools/negative_client.cpp)
target_link_libraries(negative_client PRIVATE net)

