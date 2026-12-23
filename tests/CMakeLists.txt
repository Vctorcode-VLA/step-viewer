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
