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

# 读入接口的多线程、取消和共享归组。compare 和 cancel 也可以对别的文件手工运行
add_executable(check_model_loading check_model_loading.cpp)
target_link_libraries(check_model_loading PRIVATE
    step_core tools_common TKTopAlgo TKBRep TKG3d TKMath TKernel)

set(small_assembly ${CMAKE_CURRENT_SOURCE_DIR}/samples/small_assembly.step)
add_test(NAME model_loader_thread_counts_agree
    COMMAND check_model_loading compare ${small_assembly} 2 1 4)
add_test(NAME model_loader_cancels COMMAND check_model_loading cancel ${small_assembly} 4)
add_test(NAME model_loader_groups_shared_shapes COMMAND check_model_loading grouping)

# 缓存文件的读写，不需要 STEP 文件
add_executable(check_model_cache check_model_cache.cpp)
target_link_libraries(check_model_cache PRIVATE step_core tools_common)

add_test(NAME model_cache_round_trip
    COMMAND check_model_cache ${CMAKE_CURRENT_BINARY_DIR}/model_cache)
