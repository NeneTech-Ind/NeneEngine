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

block()
    # Request a deployment log from the same vcpkg command for this executable only.
    set(import_log "")
    if(WIN32 AND VCPKG_APPLOCAL_DEPS AND NOT VCPKG_USE_LEGACY_APPLOCAL AND EXISTS "${Z_VCPKG_EXECUTABLE}")
        set(VCPKG_APPLOCAL_DEPS OFF)
        set(import_log "${CMAKE_CURRENT_BINARY_DIR}/generated/$<CONFIG>/runtime-imports.txt")
    endif()
    add_executable(NeneEngine WIN32
        "${CMAKE_CURRENT_SOURCE_DIR}/WinMain.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/NeneEngine.rc"
        "${CMAKE_CURRENT_BINARY_DIR}/NeneEngineVersion.rc"
    )
    neneengine_stage_editor_runtime("${import_log}")
endblock()
add_library(NeneBuildInfo INTERFACE)
add_dependencies(NeneBuildInfo NeneEngineBuildInfo)
target_include_directories(NeneBuildInfo INTERFACE "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_compile_definitions(NeneBuildInfo INTERFACE
    NENEENGINE_VERSION="${PROJECT_VERSION}"
    NENEENGINE_BUILD_CONFIGURATION="${build_configuration}"
)

set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/NeneEngine.rc" PROPERTIES
    OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/resources/app.ico;${PROJECT_SOURCE_DIR}/docs/assets/splash-screen.png"
)

target_sources(NeneEngine PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/../include/Win32ResourceIds.h"
)

add_subdirectory(Core)
add_subdirectory(Input)
add_subdirectory(Graphics)
add_subdirectory(ECS)
add_subdirectory(Scene)
add_subdirectory(Scripting)
add_subdirectory(GameStates)

add_library(NeneRuntime STATIC)
add_library(Nene::Runtime ALIAS NeneRuntime)
add_subdirectory(App)
add_subdirectory(Platform)

target_compile_features(NeneRuntime PUBLIC cxx_std_20)
target_include_directories(NeneRuntime PUBLIC "${PROJECT_SOURCE_DIR}/include")
target_link_libraries(NeneRuntime
    PUBLIC Nene::Core Nene::Input Nene::Platform Nene::GraphicsRuntime Nene::ECS
    PRIVATE Nene::Graphics Nene::Scene nlohmann_json::nlohmann_json
)

add_subdirectory(Editor)

if(CMAKE_CXX_COMPILER_ID STREQUAL "MSVC" AND NOT CMAKE_DISABLE_PRECOMPILE_HEADERS)
    foreach(target NeneEditor NeneECS NeneScene)
        target_precompile_headers(${target} PRIVATE <entt/entt.hpp> <glm/glm.hpp>)
    endforeach()
    target_precompile_headers(NeneEditor PRIVATE <imgui.h> <EASTL/vector.h> <EASTL/unordered_map.h>)
    target_precompile_headers(NeneScene PRIVATE <nlohmann/json.hpp>)
    target_precompile_headers(NeneLuaBindings PRIVATE <sol/sol.hpp>)
    target_precompile_headers(NeneScripting REUSE_FROM NeneLuaBindings)
endif()

# Recompile build metadata consumers when HEAD changes without reconfiguring.
set_property(SOURCE
    "${CMAKE_CURRENT_SOURCE_DIR}/WinMain.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/App/AppBootstrapService.cpp"
    APPEND PROPERTY OBJECT_DEPENDS "${build_info_header}"
)

target_link_libraries(NeneEngine PRIVATE
    Nene::Runtime Nene::Editor Nene::GameStates Nene::Loaders Nene::Scene Nene::Scripting NeneBuildInfo gdiplus shlwapi
)
target_compile_features(NeneEngine PRIVATE cxx_std_20)

include("${PROJECT_SOURCE_DIR}/cmake/Install.cmake")
