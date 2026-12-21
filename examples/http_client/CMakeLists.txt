cmake_minimum_required(VERSION 3.11)

project(http_client LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if (NOT TARGET netkit::netkit)
    find_package(netkit REQUIRED)
endif()

add_executable(http_client main.cpp)

netkit_copy_dll(http_client)

target_link_libraries(http_client PRIVATE netkit::netkit)
