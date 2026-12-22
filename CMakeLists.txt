cmake_minimum_required(VERSION 3.21)
project(step_viewer LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# 静态链接 libstdc++、libgcc 和 winpthread，使可执行文件不依赖 MSYS2 的 DLL
if(MINGW)
    add_link_options(-static)
endif()

find_package(OpenCASCADE REQUIRED CONFIG)

enable_testing()

add_subdirectory(core)
add_subdirectory(tools/common)
add_subdirectory(tools/make_test_assembly)
add_subdirectory(tools/stepbench)
