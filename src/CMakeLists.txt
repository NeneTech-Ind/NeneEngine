# NeneEngine/src/CMakeList.txt : CMake project for NeneEngine, include source and define project specific logic here.

set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/LICENSE.txt")
file(STRINGS "${CMAKE_SOURCE_DIR}/LICENSE.txt" NENEENGINE_COPYRIGHT LIMIT_COUNT 1 REGEX "^Copyright ")

configure_file(NeneEngineVersion.rc.in NeneEngineVersion.rc @ONLY)

find_package(Git REQUIRED)
set(build_info_header "${CMAKE_CURRENT_BINARY_DIR}/generated/BuildInfo.h")
set(build_info_json "${CMAKE_CURRENT_BINARY_DIR}/generated/$<CONFIG>/build-info.json")
set(build_configuration "$<IF:$<BOOL:$<CONFIG>>,$<CONFIG>,Unspecified>")

# HEAD can change between builds without a CMake reconfigure.
add_custom_target(NeneEngineBuildInfo
    COMMAND "${CMAKE_COMMAND}"
        "-DGIT_EXECUTABLE=${GIT_EXECUTABLE}"
        "-DNENEENGINE_SOURCE_DIR=${PROJECT_SOURCE_DIR}"
        "-DPROJECT_VERSION=${PROJECT_VERSION}"
        "-DNENEENGINE_BUILD_CONFIGURATION=${build_configuration}"
        "-DNENEENGINE_BUILD_INFO_TEMPLATE=${CMAKE_CURRENT_SOURCE_DIR}/BuildInfo.h.in"
        "-DNENEENGINE_BUILD_INFO_HEADER=${build_info_header}"
        "-DNENEENGINE_BUILD_INFO_JSON_TEMPLATE=${PROJECT_SOURCE_DIR}/packaging/build-info.json.in"
        "-DNENEENGINE_BUILD_INFO_JSON=${build_info_json}"
        -P "${PROJECT_SOURCE_DIR}/cmake/GenerateBuildInfo.cmake"
    BYPRODUCTS "${build_info_header}"
    VERBATIM
)

add_executable(NeneEngine WIN32
    "${CMAKE_CURRENT_SOURCE_DIR}/WinMain.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/NeneEngine.rc"
    "${CMAKE_CURRENT_BINARY_DIR}/NeneEngineVersion.rc"
)
add_dependencies(NeneEngine NeneEngineBuildInfo)

# Recompile the BuildInfo consumers when the generator changes HEAD metadata.
set_property(SOURCE
    "${CMAKE_CURRENT_SOURCE_DIR}/WinMain.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/App/AppBootstrapService.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Editor/EditorAboutWindow.cpp"
    APPEND PROPERTY OBJECT_DEPENDS "${build_info_header}"
)

set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/NeneEngine.rc" PROPERTIES
    OBJECT_DEPENDS "${CMAKE_SOURCE_DIR}/assets/icons/app.ico"
)

target_sources(NeneEngine PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/../include/Win32ResourceIds.h"
)

add_subdirectory(App)
add_subdirectory(Core)
add_subdirectory(ECS)
add_subdirectory(Editor)
add_subdirectory(Graphics)
add_subdirectory(Input)
add_subdirectory(Platform)
add_subdirectory(Scene)
add_subdirectory(Scripting)
add_subdirectory(GameStates)

target_include_directories(NeneEngine
    PRIVATE
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/../include>
        "${CMAKE_CURRENT_BINARY_DIR}/generated"
)

set(NENEENGINE_IMGUIZMO_DIR "${CMAKE_SOURCE_DIR}/external/imguizmo/src")
target_sources(NeneEngine PRIVATE
    "${NENEENGINE_IMGUIZMO_DIR}/ImGuizmo.cpp"
    "${NENEENGINE_IMGUIZMO_DIR}/ImGuizmo.h"
)
target_include_directories(NeneEngine PRIVATE "${NENEENGINE_IMGUIZMO_DIR}")

target_compile_definitions(NeneEngine PRIVATE
    NENEENGINE_VERSION="${PROJECT_VERSION}"
    NENEENGINE_BUILD_CONFIGURATION="${build_configuration}"
)

if(NENEENGINE_ENABLE_RENDER_MARKERS)
    target_compile_definitions(NeneEngine PRIVATE NENEENGINE_ENABLE_RENDER_MARKERS)
    add_custom_command(TARGET NeneEngine POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${DILIGENT_PIX_EVENT_RUNTIME_DLL_PATH}"
            "$<TARGET_FILE_DIR:NeneEngine>"
        VERBATIM
    )
    install(FILES "${DILIGENT_PIX_EVENT_RUNTIME_DLL_PATH}" DESTINATION . COMPONENT Runtime)
    install(FILES
        "${CMAKE_BINARY_DIR}/WinPixEventRuntime/license.txt"
        "${CMAKE_BINARY_DIR}/WinPixEventRuntime/ThirdPartyNotices.txt"
        DESTINATION licenses/WinPixEventRuntime
        COMPONENT Runtime
    )
endif()

if(NENEENGINE_ENABLE_TRACY)
    find_package(Tracy 0.15.0 EXACT CONFIG REQUIRED)
    target_link_libraries(NeneEngine PRIVATE Tracy::TracyClient)
    # Archives can preserve older header timestamps; changing the version must rebuild instrumented objects.
    target_compile_definitions(NeneEngine PRIVATE
        NENEENGINE_ENABLE_TRACY
        NENEENGINE_TRACY_VERSION="${TRACY_VERSION_STRING}"
    )

    # Deploy the active client DLL from its imported target for both configurations.
    add_custom_command(TARGET NeneEngine POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:Tracy::TracyClient>
            $<TARGET_FILE_DIR:NeneEngine>
    )
    install(FILES $<TARGET_FILE:Tracy::TracyClient> DESTINATION . COMPONENT Runtime)
endif()

target_include_directories(NeneEngine PRIVATE ${Stb_INCLUDE_DIR})

target_link_libraries(NeneEngine
    PRIVATE
        assimp::assimp
        spdlog::spdlog
        nlohmann_json::nlohmann_json
        EASTL
        EnTT::EnTT
        enkiTS::enkiTS
        glm::glm
        Jolt::Jolt
        ozz_animation_offline
        unofficial::lua::lua
        sol2::sol2
        Diligent-Win32Platform
        Diligent-GraphicsEngineD3D12-shared
        Diligent-TextureLoader
        Diligent-Imgui
		comdlg32
)

get_target_property(NENEENGINE_LUA_LIBRARY_TYPE unofficial::lua::lua TYPE)
if(WIN32 AND NENEENGINE_LUA_LIBRARY_TYPE STREQUAL "SHARED_LIBRARY")
    add_custom_command(TARGET NeneEngine POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<TARGET_FILE:unofficial::lua::lua>"
            "$<TARGET_FILE_DIR:NeneEngine>"
        VERBATIM
    )
    install(FILES "$<TARGET_FILE:unofficial::lua::lua>" DESTINATION . COMPONENT Runtime)
endif()

if(NENEENGINE_VCPKG_RUNTIME_DLLS)
    add_custom_command(TARGET NeneEngine POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${NENEENGINE_VCPKG_RUNTIME_DLLS}
            $<TARGET_FILE_DIR:NeneEngine>
        COMMAND_EXPAND_LISTS
    )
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

install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/../assets"
    DESTINATION .
    COMPONENT Runtime
    PATTERN "readme" EXCLUDE
    PATTERN "icons" EXCLUDE
    PATTERN "config/editor_theme.json" EXCLUDE
)

if(COMMAND copy_required_dlls)
    copy_required_dlls(NeneEngine)
else()
    message(WARNING "copy_required_dlls was not found; Diligent may not be configured correctly")
endif()

target_compile_features(NeneEngine PRIVATE cxx_std_20)
