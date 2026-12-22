# 运行生成器，检查返回值为 0 且输出文件非空。参数与 tests/samples/small_assembly.step 相同。
file(REMOVE "${OUTPUT}")
execute_process(
    COMMAND "${GENERATOR}" --out "${OUTPUT}" --parts 4 --instances 3 --features 2 --groups 2
    RESULT_VARIABLE result)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "生成器返回 ${result}")
endif()
if(NOT EXISTS "${OUTPUT}")
    message(FATAL_ERROR "没有生成文件：${OUTPUT}")
endif()
file(SIZE "${OUTPUT}" size)
if(size EQUAL 0)
    message(FATAL_ERROR "生成的文件为空：${OUTPUT}")
endif()
