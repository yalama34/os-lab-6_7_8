cmake_minimum_required(VERSION 3.16)
project(os_lab_6_7_8 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

find_package(Threads REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(ZMQ REQUIRED IMPORTED_TARGET libzmq)

add_library(os_common STATIC
    src/platforms/os_linux.c
    src/messaging/messaging_zmq.c
    src/address.c
    src/protocol.c
    src/node.c
)

target_include_directories(os_common PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/include
)

target_link_libraries(os_common PUBLIC
    Threads::Threads
    PkgConfig::ZMQ
)

add_executable(main_controller
    src/main_controller.c
    src/controller.c
    src/branch.c
    src/pending.c
    src/topology.c
    src/command.c
)

target_link_libraries(main_controller PRIVATE os_common)

add_executable(main_worker
    src/main_worker.c
    src/worker.c
    src/timer.c
)

target_link_libraries(main_worker PRIVATE os_common)

add_dependencies(main_controller main_worker)

if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    foreach(target os_common main_controller main_worker)
        target_compile_options(${target} PRIVATE
            -Wall -Wextra -Wpedantic
        )
    endforeach()
endif()
