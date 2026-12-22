# 界面程序和命令行工具共用的内核代码，不依赖界面，也不依赖 tools/
add_library(step_core STATIC
    face_area.cpp
    mesh_file.cpp
    part_convert.cpp)
target_include_directories(step_core PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(step_core
    PUBLIC TKBRep TKernel
    PRIVATE TKMesh TKTopAlgo TKGeomAlgo TKGeomBase TKG3d TKG2d TKMath)
