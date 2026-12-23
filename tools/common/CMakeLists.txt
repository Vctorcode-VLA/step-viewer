# 各命令行工具共用的代码
add_library(tools_common STATIC process_memory.cpp utf8_args.cpp)
target_include_directories(tools_common PUBLIC ${PROJECT_SOURCE_DIR}/tools)
target_link_libraries(tools_common PRIVATE psapi shell32)

# 静态链接 libstdc++、libgcc 和 winpthread，使链接本库的命令行工具和测试程序不依赖 MinGW 的 DLL。
# 界面程序要和 Qt 的 DLL 共用这些运行库，不能静态链接，所以不设成全局选项
if(MINGW)
    target_link_options(tools_common INTERFACE -static)
endif()
