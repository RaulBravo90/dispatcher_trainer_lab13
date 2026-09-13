cmake_minimum_required(VERSION 3.22)
project(dispatcher_trainer LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

add_executable(dispatcher_trainer
    src/main.cpp

    src/model/DispatcherModel.cpp
    src/model/Train.cpp
    src/model/Signal.cpp
    src/model/Route.cpp
    src/model/Incident.cpp
    src/model/ARHint.cpp

    src/visual/ConsoleVisualRenderer.cpp
)

target_include_directories(dispatcher_trainer PRIVATE include)

target_compile_options(dispatcher_trainer PRIVATE    -Wall -Wextra -Wpedantic)