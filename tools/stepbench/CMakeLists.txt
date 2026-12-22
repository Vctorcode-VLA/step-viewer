add_executable(stepbench
    main.cpp
    bench_report.cpp
    out_of_memory.cpp
    step_product.cpp
    whole_mode.cpp
    staged_mode.cpp)
target_link_libraries(stepbench PRIVATE
    step_core
    tools_common
    TKDESTEP TKXCAF TKLCAF TKCDF TKXSBase
    TKTopAlgo TKGeomAlgo TKGeomBase TKBRep TKG3d TKG2d TKMath TKernel)

find_package(Python3 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
    add_test(NAME stepbench_modes_agree
        COMMAND ${CMAKE_COMMAND}
            -DSTEPBENCH=$<TARGET_FILE:stepbench>
            -DPYTHON=${Python3_EXECUTABLE}
            -DCOMPARE=${PROJECT_SOURCE_DIR}/tools/compare_reports.py
            -DINPUT=${PROJECT_SOURCE_DIR}/tests/samples/small_assembly.step
            -DOUTPUT_DIR=${CMAKE_CURRENT_BINARY_DIR}/modes_agree
            -P ${CMAKE_CURRENT_SOURCE_DIR}/check_modes_agree.cmake)
endif()
