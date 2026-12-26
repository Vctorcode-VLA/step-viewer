# 不带界面的文件库逻辑，界面程序和测试共用。只依赖 Qt 的 Core 和 Sql，不依赖界面、OpenCASCADE 和 core/

add_library(step_library STATIC
    export_names.cpp
    file_import.cpp
    library_paths.cpp
    library_store.cpp
    machining_export.cpp
    machining_store.cpp
    xlsx_writer.cpp)
target_include_directories(step_library PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(step_library PUBLIC Qt6::Core Qt6::Sql)
