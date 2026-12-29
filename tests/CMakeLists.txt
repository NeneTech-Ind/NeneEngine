add_executable(NeneVisibilityTests EXCLUDE_FROM_ALL
    ecs/AsyncMeshGeometryTests.cpp
    ecs/VisibilityRegistryTests.cpp
    "${PROJECT_SOURCE_DIR}/src/Editor/EditorHistory.cpp"
    "${PROJECT_SOURCE_DIR}/src/Editor/EditorSceneSnapshot.cpp"
)
target_compile_definitions(NeneVisibilityTests PRIVATE NENE_TEST_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
target_link_libraries(NeneVisibilityTests PRIVATE Nene::ECS Nene::Scene Nene::Scripting)

add_executable(NeneScriptingTests EXCLUDE_FROM_ALL
    scripting/LuaSandboxTests.cpp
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
)
target_link_libraries(NeneScriptingTests PRIVATE Nene::Input Nene::Scene Nene::Scripting Diligent-Imgui)
set_target_properties(NeneScriptingTests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/scripting-tests"
)

add_executable(NeneAnimationTests EXCLUDE_FROM_ALL
    animation/SkeletonImportTests.cpp
)
target_compile_definitions(NeneAnimationTests PRIVATE
    NENE_TEST_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
    NENE_TEST_ASSET_DIR="${PROJECT_SOURCE_DIR}/assets"
)
target_link_libraries(NeneAnimationTests PRIVATE Nene::Loaders)
neneengine_copy_runtime_dlls(NeneAnimationTests)
add_test(NAME animation.skeleton-import COMMAND NeneAnimationTests)

add_executable(NeneClipPlaybackTests EXCLUDE_FROM_ALL
    animation/ClipPlaybackTests.cpp
)
target_compile_definitions(NeneClipPlaybackTests PRIVATE NENE_TEST_ASSET_DIR="${PROJECT_SOURCE_DIR}/assets")
target_link_libraries(NeneClipPlaybackTests PRIVATE Nene::Input Nene::Animation Nene::Scene ozz_animation_offline)
add_test(NAME animation.clip-playback COMMAND NeneClipPlaybackTests)

add_executable(NeneRenderTests EXCLUDE_FROM_ALL
    render/OffscreenRenderTests.cpp
)
target_include_directories(NeneRenderTests PRIVATE ${Stb_INCLUDE_DIR})
target_compile_definitions(NeneRenderTests PRIVATE
    NENE_RENDER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures/render_offscreen"
    NENE_RENDER_OUTPUT_DIR="${CMAKE_CURRENT_BINARY_DIR}/render-artifacts"
)
target_link_libraries(NeneRenderTests PRIVATE Nene::Graphics Nene::Scene ozz_animation_offline)
neneengine_deploy_render_runtime(NeneRenderTests)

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
)
target_include_directories(NeneEditorTests PRIVATE "${PROJECT_SOURCE_DIR}/src/Editor")
target_link_libraries(NeneEditorTests PRIVATE Nene::Scene Diligent-Imgui)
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
)
target_compile_definitions(NeneRuntimeLibraryTests PRIVATE
    NENE_TEST_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
)
target_include_directories(NeneRuntimeLibraryTests PRIVATE ${Stb_INCLUDE_DIR})
target_link_libraries(NeneRuntimeLibraryTests PRIVATE Nene::Core Nene::Loaders)
neneengine_copy_runtime_dlls(NeneRuntimeLibraryTests)
add_test(NAME core.runtime-libraries COMMAND NeneRuntimeLibraryTests
    "${PROJECT_SOURCE_DIR}/assets/engine/editor/about_banner.jpg")

add_executable(NeneResourceManagerTests EXCLUDE_FROM_ALL
    core/ResourceManagerTests.cpp
)
target_link_libraries(NeneResourceManagerTests PRIVATE Nene::Core)
neneengine_copy_runtime_dlls(NeneResourceManagerTests)
add_test(NAME core.resource-manager COMMAND NeneResourceManagerTests)

add_executable(NeneInputTests EXCLUDE_FROM_ALL
    input/InputDeviceTests.cpp
)
target_link_libraries(NeneInputTests PRIVATE Nene::Input)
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
