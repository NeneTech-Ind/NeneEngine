set(NENEENGINE_HEADLESS_TEST_SOURCES
    "${PROJECT_SOURCE_DIR}/src/Core/EASTLAllocator.cpp"
    "${PROJECT_SOURCE_DIR}/src/Core/JobSystem.cpp"
    "${PROJECT_SOURCE_DIR}/src/Core/JoltJobSystem.cpp"
    "${PROJECT_SOURCE_DIR}/src/Core/LogHistorySink.cpp"
    "${PROJECT_SOURCE_DIR}/src/Core/NeneLogger.cpp"
    "${PROJECT_SOURCE_DIR}/src/Core/PathResolver.cpp"
    "${PROJECT_SOURCE_DIR}/src/Core/ResourceLoadQueue.cpp"
    "${PROJECT_SOURCE_DIR}/src/Core/ResourceManager.cpp"
    "${PROJECT_SOURCE_DIR}/src/ECS/VisibilityRegistry.cpp"
    "${PROJECT_SOURCE_DIR}/src/ECS/Systems/MovementSystem.cpp"
    "${PROJECT_SOURCE_DIR}/src/ECS/Systems/PhysicsSystem.cpp"
    "${PROJECT_SOURCE_DIR}/src/ECS/World.cpp"
    "${PROJECT_SOURCE_DIR}/src/Graphics/Backend/IRenderAdapter.cpp"
    "${PROJECT_SOURCE_DIR}/src/Graphics/Loaders/MeshLoader.cpp"
    "${PROJECT_SOURCE_DIR}/src/Graphics/Runtime/GeometryBounds.cpp"
    "${PROJECT_SOURCE_DIR}/src/Graphics/Runtime/SceneAssetResolver.cpp"
    "${PROJECT_SOURCE_DIR}/src/Scene/EntitySerializer.cpp"
    "${PROJECT_SOURCE_DIR}/src/Scene/Prefab/PrefabLibrary.cpp"
    "${PROJECT_SOURCE_DIR}/src/Scripting/Bindings/EntityBindings.cpp"
    "${PROJECT_SOURCE_DIR}/src/Scripting/Bindings/ScriptEntity.cpp"
    "${PROJECT_SOURCE_DIR}/src/Scripting/Bindings/VectorBindings.cpp"
    "${PROJECT_SOURCE_DIR}/src/Scripting/Bindings/WorldBindings.cpp"
)
set(NENEENGINE_HEADLESS_TEST_LIBRARIES
    EASTL EnTT::EnTT glm::glm assimp::assimp enkiTS::enkiTS spdlog::spdlog
    Jolt::Jolt nlohmann_json::nlohmann_json unofficial::lua::lua sol2::sol2
)

add_executable(NeneVisibilityTests EXCLUDE_FROM_ALL
    ecs/AsyncMeshGeometryTests.cpp
    ecs/VisibilityRegistryTests.cpp
    "${PROJECT_SOURCE_DIR}/src/Editor/EditorHistory.cpp"
    "${PROJECT_SOURCE_DIR}/src/Editor/EditorSceneSnapshot.cpp"
    ${NENEENGINE_HEADLESS_TEST_SOURCES}
)
target_include_directories(NeneVisibilityTests PRIVATE "${PROJECT_SOURCE_DIR}/include")
target_compile_definitions(NeneVisibilityTests PRIVATE NENE_TEST_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
target_link_libraries(NeneVisibilityTests PRIVATE ${NENEENGINE_HEADLESS_TEST_LIBRARIES})

add_executable(NeneScriptingTests EXCLUDE_FROM_ALL
    scripting/LuaSandboxTests.cpp
    "${PROJECT_SOURCE_DIR}/src/ECS/Systems/ScriptSystem.cpp"
    "${PROJECT_SOURCE_DIR}/src/Editor/EditorHistory.cpp"
    "${PROJECT_SOURCE_DIR}/src/Editor/EditorPlayActions.cpp"
    "${PROJECT_SOURCE_DIR}/src/Editor/EditorScriptActions.cpp"
    "${PROJECT_SOURCE_DIR}/src/Editor/EditorScriptReloadFlow.cpp"
    "${PROJECT_SOURCE_DIR}/src/Editor/InspectorScriptEdits.cpp"
    "${PROJECT_SOURCE_DIR}/src/Editor/EditorSceneLoader.cpp"
    "${PROJECT_SOURCE_DIR}/src/Editor/EditorSceneSnapshot.cpp"
    "${PROJECT_SOURCE_DIR}/src/Editor/EditorSelection.cpp"
    "${PROJECT_SOURCE_DIR}/src/GameStates/GameStateMachine.cpp"
    "${PROJECT_SOURCE_DIR}/src/GameStates/PauseState.cpp"
    "${PROJECT_SOURCE_DIR}/src/GameStates/PlayState.cpp"
    "${PROJECT_SOURCE_DIR}/src/Input/KeyCodeStrings.cpp"
    "${PROJECT_SOURCE_DIR}/src/Scene/SceneSerializer.cpp"
    "${PROJECT_SOURCE_DIR}/src/Scene/RuntimeLevelLoader.cpp"
    "${PROJECT_SOURCE_DIR}/src/Scripting/Bindings/BehaviourBindings.cpp"
    "${PROJECT_SOURCE_DIR}/src/Scripting/Bindings/InputBindings.cpp"
    "${PROJECT_SOURCE_DIR}/src/Scripting/Bindings/LogBindings.cpp"
    "${PROJECT_SOURCE_DIR}/src/Scripting/LuaBehaviour.cpp"
    "${PROJECT_SOURCE_DIR}/src/Scripting/LuaInstructionLimit.cpp"
    "${PROJECT_SOURCE_DIR}/src/Scripting/ScriptEngine.cpp"
    "${PROJECT_SOURCE_DIR}/src/Scripting/ScriptReloadJob.cpp"
    ${NENEENGINE_HEADLESS_TEST_SOURCES}
)
target_include_directories(NeneScriptingTests PRIVATE "${PROJECT_SOURCE_DIR}/include")
target_link_libraries(NeneScriptingTests PRIVATE ${NENEENGINE_HEADLESS_TEST_LIBRARIES} Diligent-Imgui)
set_target_properties(NeneScriptingTests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/scripting-tests"
)

add_executable(NeneAnimationTests EXCLUDE_FROM_ALL
    animation/SkeletonImportTests.cpp
    "${PROJECT_SOURCE_DIR}/src/Graphics/Loaders/AnimatedModelLoader.cpp"
    "${PROJECT_SOURCE_DIR}/src/Graphics/Loaders/AnimationClipLoader.cpp"
    "${PROJECT_SOURCE_DIR}/src/Core/EASTLAllocator.cpp"
    "${PROJECT_SOURCE_DIR}/src/Core/LogHistorySink.cpp"
    "${PROJECT_SOURCE_DIR}/src/Core/NeneLogger.cpp"
    "${PROJECT_SOURCE_DIR}/src/Core/PathResolver.cpp"
    "${PROJECT_SOURCE_DIR}/src/Core/ResourceManager.cpp"
    "${PROJECT_SOURCE_DIR}/src/Graphics/Loaders/MeshLoader.cpp"
    "${PROJECT_SOURCE_DIR}/src/Graphics/Loaders/ResourceLoaderRegistration.cpp"
    "${PROJECT_SOURCE_DIR}/src/Graphics/Loaders/ShaderLoader.cpp"
    "${PROJECT_SOURCE_DIR}/src/Graphics/Loaders/SkeletonLoader.cpp"
    "${PROJECT_SOURCE_DIR}/src/Graphics/Loaders/SkinnedModelLoader.cpp"
    "${PROJECT_SOURCE_DIR}/src/Graphics/Loaders/TextureLoader.cpp"
    "${PROJECT_SOURCE_DIR}/src/Graphics/Runtime/GeometryBounds.cpp"
    "${PROJECT_SOURCE_DIR}/src/Graphics/Runtime/MeshSkinning.cpp"
)
target_include_directories(NeneAnimationTests PRIVATE "${PROJECT_SOURCE_DIR}/include")
target_compile_definitions(NeneAnimationTests PRIVATE
    NENE_TEST_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
    NENE_TEST_ASSET_DIR="${PROJECT_SOURCE_DIR}/assets"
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
    animation/ClipPlaybackTests.cpp
    "${PROJECT_SOURCE_DIR}/src/ECS/OcclusionBuffer.cpp"
    "${PROJECT_SOURCE_DIR}/src/ECS/Systems/PlayerControllerSystem.cpp"
    "${PROJECT_SOURCE_DIR}/src/ECS/Systems/RenderSystem.cpp"
    "${PROJECT_SOURCE_DIR}/src/ECS/Systems/Rendering/ColliderDebugRenderer.cpp"
    "${PROJECT_SOURCE_DIR}/src/ECS/Systems/Rendering/RenderGeometryResolver.cpp"
    "${PROJECT_SOURCE_DIR}/src/ECS/Systems/Rendering/RenderMaterialResolver.cpp"
    "${PROJECT_SOURCE_DIR}/src/Input/InputDevice.cpp"
    "${PROJECT_SOURCE_DIR}/src/Input/InputManager.cpp"
    "${PROJECT_SOURCE_DIR}/src/Scene/SceneSerializer.cpp"
    "${PROJECT_SOURCE_DIR}/src/ECS/Components/AnimationPlaybackComponent.cpp"
    "${PROJECT_SOURCE_DIR}/src/ECS/Systems/AnimationPlaybackSystem.cpp"
    "${PROJECT_SOURCE_DIR}/src/Graphics/Loaders/AnimationStateMachineLoader.cpp"
    "${PROJECT_SOURCE_DIR}/src/Graphics/Runtime/AnimationStateMachine.cpp"
    "${PROJECT_SOURCE_DIR}/src/Graphics/Loaders/AnimatedModelLoader.cpp"
    "${PROJECT_SOURCE_DIR}/src/Graphics/Loaders/AnimationClipLoader.cpp"
    "${PROJECT_SOURCE_DIR}/src/Graphics/Loaders/SkeletonLoader.cpp"
    "${PROJECT_SOURCE_DIR}/src/Graphics/Loaders/SkinnedModelLoader.cpp"
    "${PROJECT_SOURCE_DIR}/src/Graphics/Runtime/AnimationClip.cpp"
    "${PROJECT_SOURCE_DIR}/src/Graphics/Runtime/ClipPlayer.cpp"
    "${PROJECT_SOURCE_DIR}/src/Graphics/Runtime/MeshSkinning.cpp"
    "${PROJECT_SOURCE_DIR}/src/Graphics/Runtime/PoseBlend.cpp"
    "${PROJECT_SOURCE_DIR}/src/Graphics/Runtime/SkeletonPose.cpp"
    ${NENEENGINE_HEADLESS_TEST_SOURCES}
)
target_include_directories(NeneClipPlaybackTests PRIVATE "${PROJECT_SOURCE_DIR}/include")
target_compile_definitions(NeneClipPlaybackTests PRIVATE NENE_TEST_ASSET_DIR="${PROJECT_SOURCE_DIR}/assets")
target_link_libraries(NeneClipPlaybackTests PRIVATE ${NENEENGINE_HEADLESS_TEST_LIBRARIES} ozz_animation_offline)
add_test(NAME animation.clip-playback COMMAND NeneClipPlaybackTests)

add_executable(NeneRenderTests EXCLUDE_FROM_ALL
    "${PROJECT_SOURCE_DIR}/src/Graphics/Loaders/AnimatedModelLoader.cpp"
    "${PROJECT_SOURCE_DIR}/src/Graphics/Loaders/AnimationClipLoader.cpp"
    render/OffscreenRenderTests.cpp
    "${PROJECT_SOURCE_DIR}/src/Graphics/Loaders/StbImage.cpp"
    "${PROJECT_SOURCE_DIR}/src/ECS/OcclusionBuffer.cpp"
    "${PROJECT_SOURCE_DIR}/src/ECS/Systems/RenderSystem.cpp"
    "${PROJECT_SOURCE_DIR}/src/ECS/Systems/Rendering/ColliderDebugRenderer.cpp"
    "${PROJECT_SOURCE_DIR}/src/ECS/Systems/Rendering/RenderGeometryResolver.cpp"
    "${PROJECT_SOURCE_DIR}/src/ECS/Systems/Rendering/RenderMaterialResolver.cpp"
    "${PROJECT_SOURCE_DIR}/src/Graphics/Backend/DiligentDX12Adapter.cpp"
    "${PROJECT_SOURCE_DIR}/src/Graphics/Backend/DiligentDX12DrawExecutor.cpp"
    "${PROJECT_SOURCE_DIR}/src/Graphics/Backend/DiligentDX12DrawPreparation.cpp"
    "${PROJECT_SOURCE_DIR}/src/Graphics/Backend/DiligentDX12FrameGeometry.cpp"
    "${PROJECT_SOURCE_DIR}/src/Graphics/Backend/DiligentDX12FrameSkinPalettes.cpp"
    "${PROJECT_SOURCE_DIR}/src/Graphics/Backend/DiligentDX12PipelineFactory.cpp"
    "${PROJECT_SOURCE_DIR}/src/Graphics/Backend/DiligentDX12RenderTargets.cpp"
    "${PROJECT_SOURCE_DIR}/src/Graphics/Backend/DiligentDX12ResourceStore.cpp"
    "${PROJECT_SOURCE_DIR}/src/Graphics/Backend/DiligentDX12ResourceUploader.cpp"
    "${PROJECT_SOURCE_DIR}/src/Graphics/Backend/DiligentDX12SharedDevice.cpp"
    "${PROJECT_SOURCE_DIR}/src/Graphics/Loaders/ResourceLoaderRegistration.cpp"
    "${PROJECT_SOURCE_DIR}/src/Graphics/Loaders/ShaderLoader.cpp"
    "${PROJECT_SOURCE_DIR}/src/Graphics/Loaders/SkeletonLoader.cpp"
    "${PROJECT_SOURCE_DIR}/src/Graphics/Loaders/SkinnedModelLoader.cpp"
    "${PROJECT_SOURCE_DIR}/src/Graphics/Loaders/TextureLoader.cpp"
    "${PROJECT_SOURCE_DIR}/src/Graphics/Runtime/MeshSkinning.cpp"
    "${PROJECT_SOURCE_DIR}/src/Scene/SceneSerializer.cpp"
    ${NENEENGINE_HEADLESS_TEST_SOURCES}
)
target_include_directories(NeneRenderTests PRIVATE "${PROJECT_SOURCE_DIR}/include" ${Stb_INCLUDE_DIR})
target_compile_definitions(NeneRenderTests PRIVATE
    NENE_RENDER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures/render_offscreen"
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
    editor/MultiSelectionTests.cpp
    "${PROJECT_SOURCE_DIR}/src/Editor/Commands/DeleteEntitiesCommand.cpp"
    "${PROJECT_SOURCE_DIR}/src/Editor/Commands/DuplicateEntitiesCommand.cpp"
    "${PROJECT_SOURCE_DIR}/src/Editor/Commands/GroupTransformCommand.cpp"
    "${PROJECT_SOURCE_DIR}/src/Editor/Commands/ReparentEntityCommand.cpp"
    "${PROJECT_SOURCE_DIR}/src/Editor/EditorEntityActions.cpp"
    "${PROJECT_SOURCE_DIR}/src/Editor/EditorHistory.cpp"
    "${PROJECT_SOURCE_DIR}/src/Editor/EditorPanelState.cpp"
    "${PROJECT_SOURCE_DIR}/src/Editor/EditorSceneActions.cpp"
    "${PROJECT_SOURCE_DIR}/src/Editor/EditorSceneSnapshot.cpp"
    "${PROJECT_SOURCE_DIR}/src/Editor/EditorSelection.cpp"
    "${PROJECT_SOURCE_DIR}/src/Editor/EditorTitleBar.cpp"
    "${PROJECT_SOURCE_DIR}/src/Editor/EditorUnsavedSceneFlow.cpp"
    "${PROJECT_SOURCE_DIR}/src/Editor/GroupTranslation.cpp"
    "${PROJECT_SOURCE_DIR}/src/Editor/HierarchyMotionTracker.cpp"
    "${PROJECT_SOURCE_DIR}/src/Editor/HierarchyReparentDrag.cpp"
    "${PROJECT_SOURCE_DIR}/src/Editor/HierarchyTreeQueries.cpp"
    "${PROJECT_SOURCE_DIR}/src/Editor/InspectorMaterialEdits.cpp"
    "${PROJECT_SOURCE_DIR}/src/Editor/ViewportTransformEdit.cpp"
    "${PROJECT_SOURCE_DIR}/src/Scene/SceneSerializer.cpp"
    ${NENEENGINE_HEADLESS_TEST_SOURCES}
)
target_include_directories(NeneEditorTests PRIVATE "${PROJECT_SOURCE_DIR}/include" "${PROJECT_SOURCE_DIR}/src/Editor")
target_link_libraries(NeneEditorTests PRIVATE ${NENEENGINE_HEADLESS_TEST_LIBRARIES} Diligent-Imgui)
add_test(NAME editor.multi-selection COMMAND NeneEditorTests)

add_test(NAME ecs.visibility COMMAND NeneVisibilityTests)
add_test(NAME scripting.lua-sandbox COMMAND NeneScriptingTests)
add_test(NAME render.offscreen COMMAND NeneRenderTests)
add_test(NAME render.comparator COMMAND NeneRenderTests --check-comparator)
set_tests_properties(editor.multi-selection ecs.visibility scripting.lua-sandbox render.offscreen render.comparator PROPERTIES
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}" TIMEOUT 90
)

add_executable(NeneRuntimeLibraryTests EXCLUDE_FROM_ALL
    core/RuntimeLibraryTests.cpp
    "${PROJECT_SOURCE_DIR}/src/Core/EASTLAllocator.cpp"
    "${PROJECT_SOURCE_DIR}/src/Core/JobSystem.cpp"
    "${PROJECT_SOURCE_DIR}/src/Core/LogHistorySink.cpp"
    "${PROJECT_SOURCE_DIR}/src/Core/NeneLogger.cpp"
    "${PROJECT_SOURCE_DIR}/src/Core/PathResolver.cpp"
    "${PROJECT_SOURCE_DIR}/src/Graphics/Loaders/MeshLoader.cpp"
    "${PROJECT_SOURCE_DIR}/src/Graphics/Loaders/StbImage.cpp"
    "${PROJECT_SOURCE_DIR}/src/Graphics/Runtime/GeometryBounds.cpp"
)
target_include_directories(NeneRuntimeLibraryTests PRIVATE "${PROJECT_SOURCE_DIR}/include")
target_compile_definitions(NeneRuntimeLibraryTests PRIVATE
    NENE_TEST_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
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
    "${PROJECT_SOURCE_DIR}/assets/engine/editor/about_banner.jpg")

add_executable(NeneResourceManagerTests EXCLUDE_FROM_ALL
    core/ResourceManagerTests.cpp
    "${PROJECT_SOURCE_DIR}/src/Core/EASTLAllocator.cpp"
    "${PROJECT_SOURCE_DIR}/src/Core/LogHistorySink.cpp"
    "${PROJECT_SOURCE_DIR}/src/Core/NeneLogger.cpp"
    "${PROJECT_SOURCE_DIR}/src/Core/PathResolver.cpp"
    "${PROJECT_SOURCE_DIR}/src/Core/ResourceManager.cpp"
)
target_include_directories(NeneResourceManagerTests PRIVATE "${PROJECT_SOURCE_DIR}/include")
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
    input/InputDeviceTests.cpp
    "${PROJECT_SOURCE_DIR}/src/Core/EASTLAllocator.cpp"
    "${PROJECT_SOURCE_DIR}/src/Input/InputDevice.cpp"
)
target_include_directories(NeneInputTests PRIVATE "${PROJECT_SOURCE_DIR}/include")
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
