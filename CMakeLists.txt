
cmake_minimum_required(VERSION 3.22)
project(dispatcher_trainer LANGUAGES CXX)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

enable_testing()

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

add_test(
    NAME core_tests
    COMMAND test_core
)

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
