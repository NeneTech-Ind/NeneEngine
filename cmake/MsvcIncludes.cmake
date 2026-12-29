if(CMAKE_CXX_COMPILER_ID STREQUAL "MSVC" AND CMAKE_GENERATOR MATCHES "^Ninja"
   AND CMAKE_CL_SHOWINCLUDES_PREFIX MATCHES "[^ -~]")
    block(PROPAGATE CMAKE_CL_SHOWINCLUDES_PREFIX)
        set(probe_dir "${CMAKE_BINARY_DIR}/CMakeFiles/NeneShowIncludes")
        file(MAKE_DIRECTORY "${probe_dir}")
        file(WRITE "${probe_dir}/probe.h" "\n")
        file(WRITE "${probe_dir}/probe.cpp" "#include \"probe.h\"\n")
        execute_process(
            COMMAND "${CMAKE_CXX_COMPILER}" /nologo /Zs /showIncludes probe.cpp
            WORKING_DIRECTORY "${probe_dir}"
            OUTPUT_VARIABLE includes_output
            RESULT_VARIABLE probe_result
            ENCODING NONE
        )
        if(probe_result EQUAL 0 AND includes_output MATCHES "\n([^\r\n]+:[ \t]+)[A-Za-z]:[^\r\n]*probe[.]h")
            set(CMAKE_CL_SHOWINCLUDES_PREFIX "${CMAKE_MATCH_1}")
        endif()
    endblock()
endif()
