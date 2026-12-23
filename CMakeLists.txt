cmake_minimum_required(VERSION 3.21)
project(step_viewer LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(OpenCASCADE REQUIRED CONFIG)

enable_testing()

add_subdirectory(core)
add_subdirectory(app)
# 命令行工具和测试用到 Windows API，安卓版只构建界面程序
if(NOT ANDROID)
    add_subdirectory(tools/common)
    add_subdirectory(tools/make_test_assembly)
    add_subdirectory(tools/stepbench)
    add_subdirectory(tests)
endif()
