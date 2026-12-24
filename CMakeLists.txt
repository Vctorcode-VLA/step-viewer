cmake_minimum_required(VERSION 3.21)
project(step_viewer VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(OpenCASCADE REQUIRED CONFIG)
# 在这里一次找齐各目录用到的 Qt 组件。留给各目录自己找时，只找了部分组件的目录会覆盖 Qt 的部署脚本，
# cmake --install 就会失败
find_package(Qt6 6.12 REQUIRED COMPONENTS Quick GuiPrivate ShaderTools Sql)

enable_testing()

add_subdirectory(core)
add_subdirectory(library)
add_subdirectory(app)
# 命令行工具和测试用到 Windows API，安卓版只构建界面程序
if(NOT ANDROID)
    add_subdirectory(tools/common)
    add_subdirectory(tools/make_test_assembly)
    add_subdirectory(tools/stepbench)
    add_subdirectory(tests)
endif()
