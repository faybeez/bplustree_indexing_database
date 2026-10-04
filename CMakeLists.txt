cmake_minimum_required(VERSION 3.15)
project(SC3020_Project1 CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if (MINGW)
    add_compile_options(/W4 /O2)
else()
    add_compile_options(-Wall -Wextra -O3)
endif()

include_directories(include)

add_executable(sc3020_project
    src/main.cpp
    src/disk_manager.cpp
)

if (NOT MSVC)
    target_link_options(sc3020_project PRIVATE -static -static-libgcc -static-libstdc++)
endif()
