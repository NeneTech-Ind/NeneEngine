# Only redistribute imports supplied by the active vcpkg triplet. The MSVC
# runtime and the dynamically loaded graphics backend are installed separately.
if(POLICY CMP0207)
    cmake_policy(SET CMP0207 NEW)
endif()
file(GET_RUNTIME_DEPENDENCIES
    EXECUTABLES "${engine}"
    DIRECTORIES "${bin}"
    PRE_EXCLUDE_REGEXES "^api-ms-" "^ext-ms-"
    POST_EXCLUDE_REGEXES [=[^[A-Za-z]:[/\\][Ww][Ii][Nn][Dd][Oo][Ww][Ss][/\\]]=]
    RESOLVED_DEPENDENCIES_VAR imports
)
foreach(import IN LISTS imports)
    get_filename_component(name "${import}" NAME)
    file(INSTALL "${bin}/${name}" DESTINATION "${CMAKE_INSTALL_PREFIX}")
endforeach()
