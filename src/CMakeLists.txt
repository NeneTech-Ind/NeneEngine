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

set(NENEENGINE_VCPKG_TRIPLET "${VCPKG_TARGET_TRIPLET}")
if(NOT NENEENGINE_VCPKG_TRIPLET)
    if(CMAKE_SIZEOF_VOID_P EQUAL 8)
        set(NENEENGINE_VCPKG_TRIPLET "x64-windows")
    else()
        set(NENEENGINE_VCPKG_TRIPLET "x86-windows")
    endif()
endif()

set(NENEENGINE_VCPKG_ROOT_DIR "${CMAKE_BINARY_DIR}/vcpkg_installed/${NENEENGINE_VCPKG_TRIPLET}")
if(EXISTS "${NENEENGINE_VCPKG_ROOT_DIR}")
    list(PREPEND CMAKE_PREFIX_PATH "${NENEENGINE_VCPKG_ROOT_DIR}")
endif()

find_package(spdlog         CONFIG REQUIRED)
find_package(assimp         CONFIG REQUIRED)
find_package(nlohmann_json  CONFIG REQUIRED)
find_package(EASTL          CONFIG REQUIRED)
find_package(EnTT           CONFIG REQUIRED)
find_package(enkiTS         CONFIG REQUIRED)
find_package(glm            CONFIG REQUIRED)
find_package(Stb            MODULE REQUIRED)
find_package(Jolt           CONFIG REQUIRED)
find_package(unofficial-lua CONFIG REQUIRED)
find_package(sol2           CONFIG REQUIRED)

target_compile_definitions(EnTT::EnTT INTERFACE ENTT_USE_ATOMIC)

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

file(GLOB NENEENGINE_VCPKG_DEBUG_DLLS   "${NENEENGINE_VCPKG_ROOT_DIR}/debug/bin/*.dll")
file(GLOB NENEENGINE_VCPKG_RELEASE_DLLS "${NENEENGINE_VCPKG_ROOT_DIR}/bin/*.dll")
# Lua and Tracy are deployed from their imported targets for the active configuration.
list(FILTER NENEENGINE_VCPKG_DEBUG_DLLS EXCLUDE REGEX "/(lua|TracyClient)[.]dll$")
list(FILTER NENEENGINE_VCPKG_RELEASE_DLLS EXCLUDE REGEX "/(lua|TracyClient)[.]dll$")
list(FILTER NENEENGINE_VCPKG_DEBUG_DLLS EXCLUDE REGEX "/draco[.]dll$")
list(FILTER NENEENGINE_VCPKG_RELEASE_DLLS EXCLUDE REGEX "/draco[.]dll$")

set(NENEENGINE_VCPKG_RUNTIME_DLLS "${NENEENGINE_VCPKG_RELEASE_DLLS}")
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
    set(NENEENGINE_VCPKG_RUNTIME_DLLS "${NENEENGINE_VCPKG_DEBUG_DLLS}")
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

if(NOT BUILD_TESTING)
    return()
endif()

set(NENEENGINE_HEADLESS_TEST_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/Core/EASTLAllocator.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Core/JobSystem.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Core/JoltJobSystem.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Core/LogHistorySink.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Core/NeneLogger.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Core/PathResolver.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Core/ResourceLoadQueue.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Core/ResourceManager.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/ECS/VisibilityRegistry.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/ECS/Systems/MovementSystem.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/ECS/Systems/PhysicsSystem.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/ECS/World.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Graphics/Backend/IRenderAdapter.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Graphics/Loaders/MeshLoader.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Graphics/Runtime/GeometryBounds.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Graphics/Runtime/SceneAssetResolver.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Scene/EntitySerializer.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Scene/Prefab/PrefabLibrary.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Scripting/Bindings/EntityBindings.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Scripting/Bindings/ScriptEntity.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Scripting/Bindings/VectorBindings.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Scripting/Bindings/WorldBindings.cpp"
)
set(NENEENGINE_HEADLESS_TEST_LIBRARIES
    EASTL EnTT::EnTT glm::glm assimp::assimp enkiTS::enkiTS spdlog::spdlog
    Jolt::Jolt nlohmann_json::nlohmann_json unofficial::lua::lua sol2::sol2
)

add_executable(NeneVisibilityTests EXCLUDE_FROM_ALL
    "${CMAKE_CURRENT_SOURCE_DIR}/../tests/ecs/AsyncMeshGeometryTests.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/../tests/ecs/VisibilityRegistryTests.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Editor/EditorHistory.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Editor/EditorSceneSnapshot.cpp"
    ${NENEENGINE_HEADLESS_TEST_SOURCES}
)
target_include_directories(NeneVisibilityTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../include")
target_compile_definitions(NeneVisibilityTests PRIVATE NENE_TEST_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../tests/fixtures")
target_link_libraries(NeneVisibilityTests PRIVATE ${NENEENGINE_HEADLESS_TEST_LIBRARIES})

add_executable(NeneScriptingTests EXCLUDE_FROM_ALL
    "${CMAKE_CURRENT_SOURCE_DIR}/../tests/scripting/LuaSandboxTests.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/ECS/Systems/ScriptSystem.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Editor/EditorHistory.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Editor/EditorPlayActions.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Editor/EditorScriptActions.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Editor/EditorScriptReloadFlow.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Editor/InspectorScriptEdits.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Editor/EditorSceneLoader.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Editor/EditorSceneSnapshot.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Editor/EditorSelection.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/GameStates/GameStateMachine.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/GameStates/PauseState.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/GameStates/PlayState.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Input/KeyCodeStrings.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Scene/SceneSerializer.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Scene/RuntimeLevelLoader.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Scripting/Bindings/BehaviourBindings.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Scripting/Bindings/InputBindings.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Scripting/Bindings/LogBindings.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Scripting/LuaBehaviour.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Scripting/LuaInstructionLimit.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Scripting/ScriptEngine.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Scripting/ScriptReloadJob.cpp"
    ${NENEENGINE_HEADLESS_TEST_SOURCES}
)
target_include_directories(NeneScriptingTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../include")
target_link_libraries(NeneScriptingTests PRIVATE ${NENEENGINE_HEADLESS_TEST_LIBRARIES} Diligent-Imgui)
set_target_properties(NeneScriptingTests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/scripting-tests"
)

add_executable(NeneAnimationTests EXCLUDE_FROM_ALL
    "${CMAKE_SOURCE_DIR}/tests/animation/SkeletonImportTests.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Graphics/Loaders/AnimatedModelLoader.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Graphics/Loaders/AnimationClipLoader.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Core/EASTLAllocator.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Core/LogHistorySink.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Core/NeneLogger.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Core/PathResolver.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Core/ResourceManager.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Graphics/Loaders/MeshLoader.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Graphics/Loaders/ResourceLoaderRegistration.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Graphics/Loaders/ShaderLoader.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Graphics/Loaders/SkeletonLoader.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Graphics/Loaders/SkinnedModelLoader.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Graphics/Loaders/TextureLoader.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Graphics/Runtime/GeometryBounds.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Graphics/Runtime/MeshSkinning.cpp"
)
target_include_directories(NeneAnimationTests PRIVATE "${CMAKE_SOURCE_DIR}/include")
target_compile_definitions(NeneAnimationTests PRIVATE
    NENE_TEST_FIXTURE_DIR="${CMAKE_SOURCE_DIR}/tests/fixtures"
    NENE_TEST_ASSET_DIR="${CMAKE_SOURCE_DIR}/assets"
)
target_link_libraries(NeneAnimationTests PRIVATE
    EASTL glm::glm assimp::assimp nlohmann_json::nlohmann_json ozz_animation_offline spdlog::spdlog
)
if(NENEENGINE_VCPKG_RUNTIME_DLLS)
    add_custom_command(TARGET NeneAnimationTests POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${NENEENGINE_VCPKG_RUNTIME_DLLS} "$<TARGET_FILE_DIR:NeneAnimationTests>"
        COMMAND_EXPAND_LISTS VERBATIM
    )
endif()
add_test(NAME animation.skeleton-import COMMAND NeneAnimationTests)

add_executable(NeneClipPlaybackTests EXCLUDE_FROM_ALL
    "${CMAKE_SOURCE_DIR}/tests/animation/ClipPlaybackTests.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/ECS/OcclusionBuffer.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/ECS/Systems/PlayerControllerSystem.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/ECS/Systems/RenderSystem.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/ECS/Systems/Rendering/ColliderDebugRenderer.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/ECS/Systems/Rendering/RenderGeometryResolver.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/ECS/Systems/Rendering/RenderMaterialResolver.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Input/InputDevice.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Input/InputManager.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Scene/SceneSerializer.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/ECS/Components/AnimationPlaybackComponent.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/ECS/Systems/AnimationPlaybackSystem.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Graphics/Loaders/AnimationStateMachineLoader.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Graphics/Runtime/AnimationStateMachine.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Graphics/Loaders/AnimatedModelLoader.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Graphics/Loaders/AnimationClipLoader.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Graphics/Loaders/SkeletonLoader.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Graphics/Loaders/SkinnedModelLoader.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Graphics/Runtime/AnimationClip.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Graphics/Runtime/ClipPlayer.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Graphics/Runtime/MeshSkinning.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Graphics/Runtime/PoseBlend.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Graphics/Runtime/SkeletonPose.cpp"
    ${NENEENGINE_HEADLESS_TEST_SOURCES}
)
target_include_directories(NeneClipPlaybackTests PRIVATE "${CMAKE_SOURCE_DIR}/include")
target_compile_definitions(NeneClipPlaybackTests PRIVATE NENE_TEST_ASSET_DIR="${CMAKE_SOURCE_DIR}/assets")
target_link_libraries(NeneClipPlaybackTests PRIVATE ${NENEENGINE_HEADLESS_TEST_LIBRARIES} ozz_animation_offline)
add_test(NAME animation.clip-playback COMMAND NeneClipPlaybackTests)

add_executable(NeneRenderTests EXCLUDE_FROM_ALL
    "${CMAKE_CURRENT_SOURCE_DIR}/Graphics/Loaders/AnimatedModelLoader.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Graphics/Loaders/AnimationClipLoader.cpp"
    "${CMAKE_SOURCE_DIR}/tests/render/OffscreenRenderTests.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Graphics/Loaders/StbImage.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/ECS/OcclusionBuffer.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/ECS/Systems/RenderSystem.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/ECS/Systems/Rendering/ColliderDebugRenderer.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/ECS/Systems/Rendering/RenderGeometryResolver.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/ECS/Systems/Rendering/RenderMaterialResolver.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Graphics/Backend/DiligentDX12Adapter.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Graphics/Backend/DiligentDX12DrawExecutor.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Graphics/Backend/DiligentDX12DrawPreparation.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Graphics/Backend/DiligentDX12FrameGeometry.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Graphics/Backend/DiligentDX12FrameSkinPalettes.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Graphics/Backend/DiligentDX12PipelineFactory.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Graphics/Backend/DiligentDX12RenderTargets.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Graphics/Backend/DiligentDX12ResourceStore.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Graphics/Backend/DiligentDX12ResourceUploader.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Graphics/Backend/DiligentDX12SharedDevice.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Graphics/Loaders/ResourceLoaderRegistration.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Graphics/Loaders/ShaderLoader.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Graphics/Loaders/SkeletonLoader.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Graphics/Loaders/SkinnedModelLoader.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Graphics/Loaders/TextureLoader.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Graphics/Runtime/MeshSkinning.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Scene/SceneSerializer.cpp"
    ${NENEENGINE_HEADLESS_TEST_SOURCES}
)
target_include_directories(NeneRenderTests PRIVATE "${CMAKE_SOURCE_DIR}/include" ${Stb_INCLUDE_DIR})
target_compile_definitions(NeneRenderTests PRIVATE
    NENE_RENDER_FIXTURE_DIR="${CMAKE_SOURCE_DIR}/tests/fixtures/render_offscreen"
    NENE_RENDER_OUTPUT_DIR="${CMAKE_CURRENT_BINARY_DIR}/render-artifacts"
)
target_link_libraries(NeneRenderTests PRIVATE ${NENEENGINE_HEADLESS_TEST_LIBRARIES}
    Diligent-Win32Platform Diligent-GraphicsEngineD3D12-shared Diligent-TextureLoader ozz_animation_offline
)
if(NENEENGINE_ENABLE_RENDER_MARKERS)
    target_compile_definitions(NeneRenderTests PRIVATE NENEENGINE_ENABLE_RENDER_MARKERS)
    add_custom_command(TARGET NeneRenderTests POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${DILIGENT_PIX_EVENT_RUNTIME_DLL_PATH}" "$<TARGET_FILE_DIR:NeneRenderTests>"
        VERBATIM
    )
endif()
if(NENEENGINE_VCPKG_RUNTIME_DLLS)
    add_custom_command(TARGET NeneRenderTests POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${NENEENGINE_VCPKG_RUNTIME_DLLS} "$<TARGET_FILE_DIR:NeneRenderTests>"
        COMMAND_EXPAND_LISTS VERBATIM
    )
endif()
add_custom_command(TARGET NeneRenderTests POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "$<TARGET_FILE:Diligent-GraphicsEngineD3D12-shared>" "$<TARGET_FILE_DIR:NeneRenderTests>"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "$<TARGET_FILE:unofficial::lua::lua>" "$<TARGET_FILE_DIR:NeneRenderTests>"
    VERBATIM
)
add_executable(NeneEditorTests EXCLUDE_FROM_ALL
    "${CMAKE_SOURCE_DIR}/tests/editor/MultiSelectionTests.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Editor/Commands/DeleteEntitiesCommand.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Editor/Commands/DuplicateEntitiesCommand.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Editor/Commands/GroupTransformCommand.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Editor/Commands/ReparentEntityCommand.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Editor/EditorEntityActions.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Editor/EditorHistory.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Editor/EditorPanelState.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Editor/EditorSceneActions.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Editor/EditorSceneSnapshot.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Editor/EditorSelection.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Editor/EditorTitleBar.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Editor/EditorUnsavedSceneFlow.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Editor/GroupTranslation.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Editor/HierarchyMotionTracker.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Editor/HierarchyReparentDrag.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Editor/HierarchyTreeQueries.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Editor/InspectorMaterialEdits.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Editor/ViewportTransformEdit.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Scene/SceneSerializer.cpp"
    ${NENEENGINE_HEADLESS_TEST_SOURCES}
)
target_include_directories(NeneEditorTests PRIVATE "${CMAKE_SOURCE_DIR}/include" "${CMAKE_CURRENT_SOURCE_DIR}/Editor")
target_link_libraries(NeneEditorTests PRIVATE ${NENEENGINE_HEADLESS_TEST_LIBRARIES} Diligent-Imgui)
add_test(NAME editor.multi-selection COMMAND NeneEditorTests)

add_test(NAME ecs.visibility COMMAND NeneVisibilityTests)
add_test(NAME scripting.lua-sandbox COMMAND NeneScriptingTests)
add_test(NAME render.offscreen COMMAND NeneRenderTests)
add_test(NAME render.comparator COMMAND NeneRenderTests --check-comparator)
set_tests_properties(editor.multi-selection ecs.visibility scripting.lua-sandbox render.offscreen render.comparator PROPERTIES
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" TIMEOUT 90
)
add_executable(NeneRuntimeLibraryTests EXCLUDE_FROM_ALL
    "${CMAKE_SOURCE_DIR}/tests/core/RuntimeLibraryTests.cpp"
    Core/EASTLAllocator.cpp
    Core/JobSystem.cpp
    Core/LogHistorySink.cpp
    Core/NeneLogger.cpp
    Core/PathResolver.cpp
    Graphics/Loaders/MeshLoader.cpp
    Graphics/Loaders/StbImage.cpp
    Graphics/Runtime/GeometryBounds.cpp
)
target_include_directories(NeneRuntimeLibraryTests PRIVATE "${CMAKE_SOURCE_DIR}/include")
target_compile_definitions(NeneRuntimeLibraryTests PRIVATE
    NENE_TEST_FIXTURE_DIR="${CMAKE_SOURCE_DIR}/tests/fixtures"
)
target_link_libraries(NeneRuntimeLibraryTests PRIVATE
    EASTL glm::glm assimp::assimp enkiTS::enkiTS spdlog::spdlog
)
if(NENEENGINE_VCPKG_RUNTIME_DLLS)
    add_custom_command(TARGET NeneRuntimeLibraryTests POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${NENEENGINE_VCPKG_RUNTIME_DLLS} "$<TARGET_FILE_DIR:NeneRuntimeLibraryTests>"
        COMMAND_EXPAND_LISTS VERBATIM
    )
endif()
add_test(NAME core.runtime-libraries COMMAND NeneRuntimeLibraryTests
    "${CMAKE_SOURCE_DIR}/assets/engine/editor/about_banner.jpg")

add_executable(NeneResourceManagerTests EXCLUDE_FROM_ALL
    "${CMAKE_SOURCE_DIR}/tests/core/ResourceManagerTests.cpp"
    Core/EASTLAllocator.cpp
    Core/LogHistorySink.cpp
    Core/NeneLogger.cpp
    Core/PathResolver.cpp
    Core/ResourceManager.cpp
)
target_include_directories(NeneResourceManagerTests PRIVATE "${CMAKE_SOURCE_DIR}/include")
target_link_libraries(NeneResourceManagerTests PRIVATE EASTL spdlog::spdlog)
if(NENEENGINE_VCPKG_RUNTIME_DLLS)
    add_custom_command(TARGET NeneResourceManagerTests POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${NENEENGINE_VCPKG_RUNTIME_DLLS} "$<TARGET_FILE_DIR:NeneResourceManagerTests>"
        COMMAND_EXPAND_LISTS VERBATIM
    )
endif()
add_test(NAME core.resource-manager COMMAND NeneResourceManagerTests)

add_executable(NeneInputTests EXCLUDE_FROM_ALL
    "${CMAKE_SOURCE_DIR}/tests/input/InputDeviceTests.cpp"
    Core/EASTLAllocator.cpp
    Input/InputDevice.cpp
)
target_include_directories(NeneInputTests PRIVATE "${CMAKE_SOURCE_DIR}/include")
target_link_libraries(NeneInputTests PRIVATE EASTL glm::glm)
add_test(NAME input.device COMMAND NeneInputTests)

add_custom_target(check-tests
    COMMAND ${CMAKE_CTEST_COMMAND} -C $<CONFIG>
        --output-on-failure --no-tests=error
    DEPENDS NeneRuntimeLibraryTests NeneResourceManagerTests NeneInputTests
        NeneEditorTests NeneVisibilityTests NeneScriptingTests NeneRenderTests
        NeneAnimationTests NeneClipPlaybackTests
    WORKING_DIRECTORY "${CMAKE_BINARY_DIR}"
    USES_TERMINAL VERBATIM
)
add_custom_target(check-render
    COMMAND ${CMAKE_CTEST_COMMAND} -C $<CONFIG>
        -R "^render[.]" --output-on-failure --no-tests=error
    DEPENDS NeneRenderTests
    WORKING_DIRECTORY "${CMAKE_BINARY_DIR}"
    USES_TERMINAL VERBATIM
)
