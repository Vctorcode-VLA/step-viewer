# 界面程序和命令行工具共用的内核代码，不依赖界面，也不依赖 tools/
# 界面代码只包含 mesh_data.h 和 model_loader.h，这两个头文件不得包含 OpenCASCADE 头文件
add_library(step_core STATIC
    assembly_parts.cpp
    face_area.cpp
    face_mesh.cpp
    mesh_file.cpp
    model_loader.cpp
    part_convert.cpp)
target_include_directories(step_core PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(step_core
    PUBLIC TKLCAF TKBRep TKernel
    PRIVATE
        TKDESTEP TKXCAF TKCDF TKXSBase
        TKMesh TKTopAlgo TKGeomAlgo TKGeomBase TKG3d TKG2d TKMath)
