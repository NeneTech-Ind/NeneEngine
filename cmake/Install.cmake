# CPack also installs Runtime on release branches with BUILD_TESTING disabled.
install(CODE "
    execute_process(COMMAND [==[${Python3_EXECUTABLE}]==] [==[${runtime_asset_validator}]==]
        COMMAND_ERROR_IS_FATAL ANY)
" COMPONENT Runtime)

include("${CMAKE_CURRENT_LIST_DIR}/InstallLicenses.cmake")

install(TARGETS
    NeneEngine
    Diligent-GraphicsEngineD3D12-shared
    RUNTIME DESTINATION .
    COMPONENT Runtime
)

install(FILES "${build_info_json}" DESTINATION . COMPONENT Runtime)

if(WIN32 AND MSVC)
    install(FILES
        "$<TARGET_PDB_FILE:NeneEngine>"
        "$<TARGET_PDB_FILE:Diligent-GraphicsEngineD3D12-shared>"
        "${build_info_json}"
        DESTINATION .
        CONFIGURATIONS RelWithDebInfo
        COMPONENT Symbols
    )
endif()

if(NENEENGINE_ENABLE_RENDER_MARKERS)
    install(FILES "${DILIGENT_PIX_EVENT_RUNTIME_DLL_PATH}" DESTINATION . COMPONENT Runtime)
endif()

install(CODE "
    set(engine \"$<TARGET_FILE:NeneEngine>\")
    set(bin \"${NENEENGINE_VCPKG_ROOT_DIR}/$<$<CONFIG:Debug>:debug/>bin\")
    include(\"${CMAKE_CURRENT_LIST_DIR}/InstallRuntimeDependencies.cmake\")
" COMPONENT Runtime)

configure_file("${CMAKE_SOURCE_DIR}/packaging/README.txt.in" "${CMAKE_CURRENT_BINARY_DIR}/README.txt" @ONLY NEWLINE_STYLE CRLF)
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/README.txt"
    "${CMAKE_SOURCE_DIR}/LICENSE.txt"
    "${CMAKE_SOURCE_DIR}/THIRD_PARTY_NOTICES.txt"
    DESTINATION .
    COMPONENT Runtime
)

set(runtime_manifest "${PROJECT_SOURCE_DIR}/packaging/runtime-assets.txt")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${runtime_manifest}")
file(STRINGS "${runtime_manifest}" runtime_assets ENCODING UTF-8)
foreach(asset IN LISTS runtime_assets)
    if(NOT asset MATCHES "^assets/" OR asset MATCHES "(^|/)[.][.](/|$)"
       OR NOT EXISTS "${PROJECT_SOURCE_DIR}/${asset}" OR IS_DIRECTORY "${PROJECT_SOURCE_DIR}/${asset}")
        message(FATAL_ERROR "Invalid runtime asset in ${runtime_manifest}: ${asset}")
    endif()
    get_filename_component(asset_directory "${asset}" DIRECTORY)
    install(FILES "${PROJECT_SOURCE_DIR}/${asset}" DESTINATION "${asset_directory}" COMPONENT Runtime)
endforeach()
