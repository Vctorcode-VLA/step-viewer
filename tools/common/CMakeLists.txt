# 各命令行工具共用的代码
add_library(tools_common STATIC process_memory.cpp utf8_args.cpp)
target_include_directories(tools_common PUBLIC ${PROJECT_SOURCE_DIR}/tools)
target_link_libraries(tools_common PRIVATE psapi shell32)
