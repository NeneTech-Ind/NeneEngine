install(FILES "${NENEENGINE_OZZ_ANIMATION_ROOT}/LICENSE.md"
    DESTINATION licenses/ozz-animation
    COMPONENT Runtime
)

if(NENEENGINE_ENABLE_RENDER_MARKERS)
    install(FILES
        "${CMAKE_BINARY_DIR}/WinPixEventRuntime/license.txt"
        "${CMAKE_BINARY_DIR}/WinPixEventRuntime/ThirdPartyNotices.txt"
        DESTINATION licenses/WinPixEventRuntime
        COMPONENT Runtime
    )
endif()

if(NENEENGINE_APP_DLLS)
    install(FILES ${NENEENGINE_APP_DLLS} DESTINATION . COMPONENT Runtime)
endif()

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

if(NENEENGINE_VCPKG_DEBUG_DLLS)
    install(FILES ${NENEENGINE_VCPKG_DEBUG_DLLS}
        CONFIGURATIONS Debug
        DESTINATION .
        COMPONENT Runtime
    )
endif()

if(NENEENGINE_VCPKG_RELEASE_DLLS)
    install(FILES ${NENEENGINE_VCPKG_RELEASE_DLLS}
        CONFIGURATIONS Release RelWithDebInfo MinSizeRel
        DESTINATION .
        COMPONENT Runtime
    )
endif()

configure_file("${CMAKE_SOURCE_DIR}/packaging/README.txt.in" "${CMAKE_CURRENT_BINARY_DIR}/README.txt" @ONLY NEWLINE_STYLE CRLF)
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/README.txt"
    "${CMAKE_SOURCE_DIR}/LICENSE.txt"
    "${CMAKE_SOURCE_DIR}/THIRD_PARTY_NOTICES.txt"
    DESTINATION .
    COMPONENT Runtime
)

set(CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS_SKIP TRUE)
include(InstallRequiredSystemLibraries)
list(FILTER CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS INCLUDE REGEX "/(msvcp140(_2)?|vcruntime140|vcruntime140_1)[.]dll$")
install(PROGRAMS ${CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS} DESTINATION . COMPONENT Runtime)

install(DIRECTORY "${PROJECT_SOURCE_DIR}/assets"
    DESTINATION .
    COMPONENT Runtime
    PATTERN "readme" EXCLUDE
    PATTERN "icons" EXCLUDE
    PATTERN "config/editor_theme.json" EXCLUDE
)
