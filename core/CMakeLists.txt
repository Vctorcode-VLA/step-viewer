# 界面程序和命令行工具共用的内核代码，不依赖界面，也不依赖 tools/
# 界面代码只包含 mesh_data.h、part_geometry.h、model_loader.h、model_cache.h、model_picking.h、measurement.h 和 part_export.h，这七个头文件不得包含 OpenCASCADE 头文件
add_library(step_core STATIC
    assembly_nodes.cpp
    assembly_parts.cpp
    face_area.cpp
    face_mesh.cpp
    large_block_cache.cpp
    measurement.cpp
    mesh_closure.cpp
    mesh_file.cpp
    model_cache.cpp
    model_loader.cpp
    model_picking.cpp
    part_convert.cpp
    part_export.cpp
    part_geometry_extract.cpp
    part_processing.cpp
    step_reader.cpp)
target_include_directories(step_core PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(step_core
    PUBLIC TKLCAF TKBRep TKernel
    PRIVATE
        TKDESTEP TKXCAF TKCDF TKXSBase
        TKMesh TKTopAlgo TKGeomAlgo TKGeomBase TKG3d TKG2d TKMath)

# 让 OpenCASCADE 的内存申请和释放经过 large_block_cache.cpp，原因见 large_block_cache.h。
# 替换函数用的是 64 位 MinGW 的符号名，所以只在 MinGW 上启用。--wrap 只对静态链接的 OpenCASCADE 有效；-u 保证没有用到 LoadStepModel 的程序也能找到替换函数
if(MINGW)
    get_target_property(occt_library_type TKernel TYPE)
    if(NOT occt_library_type STREQUAL "STATIC_LIBRARY")
        message(WARNING "OpenCASCADE 不是静态库，large_block_cache 不会生效，多线程处理零件会很慢")
    endif()
    foreach(symbol IN ITEMS
            _ZN8Standard8AllocateEy _ZN8Standard15AllocateOptimalEy _ZN8Standard4FreeEPv)
        target_link_options(step_core INTERFACE
            "LINKER:--wrap=${symbol}" "LINKER:-u,__wrap_${symbol}")
    endforeach()
endif()
