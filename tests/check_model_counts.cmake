# 对同一个文件运行 stepbench whole 和 write_model_counts，检查零件数、实例总数、
# 中等一级三角形总数和没有网格的面数一致。
# 没有网格的面数：stepbench 报的是三级中的最大值，LoadStepModel 只划中等一级，
# 两者只在各级缺面数相同的文件上相等；现有样例各级都是 0。
file(REMOVE_RECURSE "${OUTPUT_DIR}")
file(MAKE_DIRECTORY "${OUTPUT_DIR}")
execute_process(
    COMMAND "${STEPBENCH}" whole "${INPUT}"
        --cache "${OUTPUT_DIR}/cache" --report "${OUTPUT_DIR}/stepbench.json"
    RESULT_VARIABLE result)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "stepbench whole 返回 ${result}")
endif()
execute_process(
    COMMAND "${WRITE_MODEL_COUNTS}" "${INPUT}" "${OUTPUT_DIR}/model_loader.json"
    RESULT_VARIABLE result)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "write_model_counts 返回 ${result}")
endif()

file(READ "${OUTPUT_DIR}/stepbench.json" report)
string(JSON unique_parts GET "${report}" unique_parts)
string(JSON instances_total GET "${report}" instances_total)
if(unique_parts EQUAL 0)
    message(FATAL_ERROR "stepbench 的报告里没有零件，无法证明一致")
endif()
set(medium_triangles 0)
set(faces_without_mesh 0)
math(EXPR last_part "${unique_parts} - 1")
foreach(i RANGE ${last_part})
    string(JSON triangles GET "${report}" parts ${i} triangles 1) # 由粗到细，1 是中等
    string(JSON faces GET "${report}" parts ${i} faces_without_mesh)
    math(EXPR medium_triangles "${medium_triangles} + ${triangles}")
    math(EXPR faces_without_mesh "${faces_without_mesh} + ${faces}")
endforeach()

file(READ "${OUTPUT_DIR}/model_loader.json" counts)
foreach(name unique_parts instances_total medium_triangles faces_without_mesh)
    string(JSON actual GET "${counts}" ${name})
    message(STATUS "${name}：stepbench ${${name}}，LoadStepModel ${actual}")
    if(NOT actual EQUAL ${name})
        message(SEND_ERROR "${name} 不一致")
    endif()
endforeach()
