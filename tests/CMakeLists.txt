if(CMAKE_GENERATOR MATCHES "^Ninja")
    set_property(GLOBAL APPEND PROPERTY JOB_POOLS nene_test_link=1)
    set(CMAKE_JOB_POOL_LINK nene_test_link)
endif()

add_executable(NeneVisibilityTests EXCLUDE_FROM_ALL
    ecs/AsyncMeshGeometryTests.cpp
    ecs/VisibilityRegistryTests.cpp
)
target_compile_definitions(NeneVisibilityTests PRIVATE NENE_TEST_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
target_link_libraries(NeneVisibilityTests PRIVATE Nene::Editor Nene::ECS Nene::Loaders Nene::Scene Nene::LuaBindings)

add_executable(NeneScriptingTests EXCLUDE_FROM_ALL
    scripting/LuaSandboxTests.cpp
)
target_link_libraries(NeneScriptingTests PRIVATE
    Nene::Editor Nene::GameStates Nene::Input Nene::Scene Nene::Scripting Nene::LuaBindings
)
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
target_link_libraries(NeneAnimationTests PRIVATE Nene::Core Nene::Loaders)
add_test(NAME animation.skeleton-import COMMAND NeneAnimationTests)

add_executable(NeneClipPlaybackTests EXCLUDE_FROM_ALL
    animation/ClipPlaybackTests.cpp
)
target_compile_definitions(NeneClipPlaybackTests PRIVATE NENE_TEST_ASSET_DIR="${PROJECT_SOURCE_DIR}/assets")
target_link_libraries(NeneClipPlaybackTests PRIVATE
    Nene::Loaders Nene::Input Nene::Animation Nene::Scene ozz_animation_offline
)
add_test(NAME animation.clip-playback COMMAND NeneClipPlaybackTests)

add_executable(NeneRenderTests EXCLUDE_FROM_ALL
    render/OffscreenRenderTests.cpp
)
target_include_directories(NeneRenderTests PRIVATE ${Stb_INCLUDE_DIR})
target_compile_definitions(NeneRenderTests PRIVATE
    NENE_RENDER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures/render_offscreen"
    NENE_RENDER_OUTPUT_DIR="${CMAKE_CURRENT_BINARY_DIR}/render-artifacts"
)
target_link_libraries(NeneRenderTests PRIVATE Nene::Loaders Nene::Graphics Nene::Scene ozz_animation_offline)
neneengine_deploy_render_runtime(NeneRenderTests)

add_executable(NeneEditorTests EXCLUDE_FROM_ALL
    editor/MultiSelectionTests.cpp
)
target_include_directories(NeneEditorTests PRIVATE "${PROJECT_SOURCE_DIR}/src/Editor")
target_link_libraries(NeneEditorTests PRIVATE Nene::Editor)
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
add_test(NAME core.runtime-libraries COMMAND NeneRuntimeLibraryTests
    "${PROJECT_SOURCE_DIR}/assets/engine/editor/about_banner.jpg")

add_executable(NeneResourceManagerTests EXCLUDE_FROM_ALL
    core/ResourceManagerTests.cpp
)
target_link_libraries(NeneResourceManagerTests PRIVATE Nene::Core)
add_test(NAME core.resource-manager COMMAND NeneResourceManagerTests)

add_executable(NeneInputTests EXCLUDE_FROM_ALL
    input/InputDeviceTests.cpp
)
target_link_libraries(NeneInputTests PRIVATE Nene::Input)
add_test(NAME input.device COMMAND NeneInputTests)

add_executable(NeneSceneTests EXCLUDE_FROM_ALL scene/SceneSerializationTests.cpp)
target_link_libraries(NeneSceneTests PRIVATE Nene::Scene)
add_test(NAME scene.serialization COMMAND NeneSceneTests)

add_executable(NenePhysicsTests EXCLUDE_FROM_ALL ecs/PhysicsSystemTests.cpp)
target_link_libraries(NenePhysicsTests PRIVATE Nene::ECS)
add_test(NAME ecs.physics COMMAND NenePhysicsTests)

add_test(NAME assets.runtime COMMAND Python3::Interpreter "${runtime_asset_validator}")
add_test(NAME assets.validator COMMAND Python3::Interpreter -B
    "${CMAKE_CURRENT_SOURCE_DIR}/assets/test_runtime_assets.py")

include(cmake/LibraryBoundaries.cmake)

add_custom_target(check-tests
    COMMAND ${CMAKE_CTEST_COMMAND} -C $<CONFIG>
        --output-on-failure --no-tests=error
    DEPENDS NeneRuntimeLibraryTests NeneResourceManagerTests NeneInputTests
        NeneEditorTests NeneVisibilityTests NeneScriptingTests NeneRenderTests
        NeneAnimationTests NeneClipPlaybackTests NeneSceneTests NenePhysicsTests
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
