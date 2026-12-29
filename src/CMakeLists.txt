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
endif()

if(NENEENGINE_ENABLE_TRACY)
    find_package(Tracy 0.15.0 EXACT CONFIG REQUIRED)
    target_link_libraries(NeneEngine PRIVATE Tracy::TracyClient)
    # Archives can preserve older header timestamps; changing the version must rebuild instrumented objects.
    target_compile_definitions(NeneEngine PRIVATE
        NENEENGINE_ENABLE_TRACY
        NENEENGINE_TRACY_VERSION="${TRACY_VERSION_STRING}"
    )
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

target_compile_features(NeneEngine PRIVATE cxx_std_20)

neneengine_deploy_app_runtime()
include("${PROJECT_SOURCE_DIR}/cmake/Install.cmake")
