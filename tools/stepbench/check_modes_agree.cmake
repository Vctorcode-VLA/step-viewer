# 对同一个文件先后运行 whole 和 staged，再用比对脚本检查结果一致。
file(REMOVE_RECURSE "${OUTPUT_DIR}")
file(MAKE_DIRECTORY "${OUTPUT_DIR}")
foreach(mode whole staged)
    execute_process(
        COMMAND "${STEPBENCH}" ${mode} "${INPUT}"
            --cache "${OUTPUT_DIR}/${mode}-cache" --report "${OUTPUT_DIR}/${mode}.json"
        RESULT_VARIABLE result)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "stepbench ${mode} 返回 ${result}")
    endif()
endforeach()
execute_process(
    COMMAND "${PYTHON}" "${COMPARE}" "${OUTPUT_DIR}/whole.json" "${OUTPUT_DIR}/staged.json"
    RESULT_VARIABLE result)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "两种模式的结果不一致")
endif()
