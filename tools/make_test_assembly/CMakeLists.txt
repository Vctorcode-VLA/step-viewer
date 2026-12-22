add_executable(make_test_assembly main.cpp)
target_link_libraries(make_test_assembly PRIVATE
    tools_common
    TKDESTEP TKXCAF TKLCAF TKCDF TKXSBase
    TKFillet TKBO TKPrim TKTopAlgo TKGeomAlgo TKGeomBase TKBRep TKG3d TKG2d TKMath TKernel)

add_test(NAME make_test_assembly_small
    COMMAND ${CMAKE_COMMAND}
        -DGENERATOR=$<TARGET_FILE:make_test_assembly>
        -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/small_assembly.step
        -P ${CMAKE_CURRENT_SOURCE_DIR}/check_output.cmake)
