# 界面用的读入接口与 stepbench 的 whole 模式对同一个文件应得到相同的数量
add_executable(write_model_counts write_model_counts.cpp)
target_link_libraries(write_model_counts PRIVATE step_core tools_common)

add_test(NAME model_loader_matches_stepbench
    COMMAND ${CMAKE_COMMAND}
        -DWRITE_MODEL_COUNTS=$<TARGET_FILE:write_model_counts>
        -DSTEPBENCH=$<TARGET_FILE:stepbench>
        -DINPUT=${CMAKE_CURRENT_SOURCE_DIR}/samples/small_assembly.step
        -DOUTPUT_DIR=${CMAKE_CURRENT_BINARY_DIR}/model_loader
        -P ${CMAKE_CURRENT_SOURCE_DIR}/check_model_counts.cmake)

# 读入接口的多线程、取消、共享归组、装配层级和颜色。compare 和 cancel 也可以对别的文件手工运行
add_executable(check_model_loading check_model_loading.cpp)
target_link_libraries(check_model_loading PRIVATE
    step_core tools_common
    TKDESTEP TKXCAF TKLCAF TKCDF TKXSBase
    TKPrim TKTopAlgo TKGeomAlgo TKGeomBase TKBRep TKG3d TKG2d TKMath TKernel)

set(small_assembly ${CMAKE_CURRENT_SOURCE_DIR}/samples/small_assembly.step)
add_test(NAME model_loader_thread_counts_agree
    COMMAND check_model_loading compare ${small_assembly} 2 1 4)
add_test(NAME model_loader_cancels COMMAND check_model_loading cancel ${small_assembly} 4)
add_test(NAME model_loader_groups_shared_shapes COMMAND check_model_loading grouping)
add_test(NAME model_loader_builds_hierarchy
    COMMAND check_model_loading hierarchy ${small_assembly})
add_test(NAME assembly_nodes_follow_removed_parts COMMAND check_model_loading node-removal)
add_test(NAME model_loader_resolves_colors
    COMMAND check_model_loading colors ${CMAKE_CURRENT_BINARY_DIR}/colored_assembly.step)

# 测量用的几何参数：小样例和现造的圆锥、球、圆环、带圆弧边的面
add_executable(check_part_geometry check_part_geometry.cpp)
target_link_libraries(check_part_geometry PRIVATE
    step_core tools_common TKPrim TKTopAlgo TKGeomAlgo TKGeomBase TKBRep TKG3d TKG2d TKMath TKernel)

add_test(NAME part_geometry_extraction COMMAND check_part_geometry ${small_assembly})

# 缓存文件的读写，不需要 STEP 文件
add_executable(check_model_cache check_model_cache.cpp)
target_link_libraries(check_model_cache PRIVATE step_core tools_common)

add_test(NAME model_cache_round_trip
    COMMAND check_model_cache ${CMAKE_CURRENT_BINARY_DIR}/model_cache)

# 把零件各写成一个 STEP 文件
add_executable(check_part_export check_part_export.cpp)
target_link_libraries(check_part_export PRIVATE step_core tools_common)

add_test(NAME part_export
    COMMAND check_part_export ${small_assembly} ${CMAKE_CURRENT_BINARY_DIR}/part_export)

# 点选的射线求交，不需要 STEP 文件
add_executable(check_model_picking check_model_picking.cpp)
target_link_libraries(check_model_picking PRIVATE step_core tools_common)

add_test(NAME model_picking COMMAND check_model_picking)

# 测量的数值和顺序，不需要 STEP 文件
add_executable(check_measurement check_measurement.cpp)
target_link_libraries(check_measurement PRIVATE step_core tools_common)

add_test(NAME measurement COMMAND check_measurement)

# 装配树的选择、隐藏和孤立，不需要 STEP 文件，也不依赖 Qt
add_executable(check_assembly_state check_assembly_state.cpp ${PROJECT_SOURCE_DIR}/app/assembly_state.cpp)
target_link_libraries(check_assembly_state PRIVATE step_core tools_common)

add_test(NAME assembly_state COMMAND check_assembly_state)

# 触摸手势的分辨，不需要 STEP 文件，也不依赖 Qt
add_executable(check_touch_gesture check_touch_gesture.cpp ${PROJECT_SOURCE_DIR}/app/touch_gesture.cpp)
target_include_directories(check_touch_gesture PRIVATE ${PROJECT_SOURCE_DIR})
target_link_libraries(check_touch_gesture PRIVATE tools_common)

add_test(NAME touch_gesture COMMAND check_touch_gesture)

# 从实例矩阵取零件坐标系，不需要 STEP 文件，也不依赖 Qt
add_executable(check_part_axes check_part_axes.cpp ${PROJECT_SOURCE_DIR}/app/part_axes.cpp)
target_include_directories(check_part_axes PRIVATE ${PROJECT_SOURCE_DIR})
target_link_libraries(check_part_axes PRIVATE tools_common)

add_test(NAME part_axes COMMAND check_part_axes)

# 文件库。依赖 Qt 的动态库，所以不链接带 -static 的 tools_common
add_executable(check_file_library check_file_library.cpp)
target_link_libraries(check_file_library PRIVATE step_library)

add_test(NAME file_library
    COMMAND check_file_library ${small_assembly} ${CMAKE_CURRENT_BINARY_DIR}/file_library)
# 加工区导出的文件名处理和 xlsx 写出
add_executable(check_machining_export check_machining_export.cpp)
target_link_libraries(check_machining_export PRIVATE step_library)

add_test(NAME machining_export
    COMMAND check_machining_export ${CMAKE_CURRENT_BINARY_DIR}/machining_export)

# 不带预设直接运行 ctest 时，PATH 上可能没有 Qt，或先找到别的 gcc 的运行库
get_filename_component(qt_bin_dir "${Qt6_DIR}/../../../bin" ABSOLUTE)
get_filename_component(compiler_bin_dir "${CMAKE_CXX_COMPILER}" DIRECTORY)
set_tests_properties(file_library machining_export PROPERTIES ENVIRONMENT_MODIFICATION
    "PATH=path_list_prepend:${qt_bin_dir};PATH=path_list_prepend:${compiler_bin_dir}")
