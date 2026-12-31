add_library(NeneECS STATIC
    "${PROJECT_SOURCE_DIR}/include/ECS/ScriptFieldValue.h"
    # Field metadata is shared by the editor and Lua without requiring the Lua runtime.
    "${PROJECT_SOURCE_DIR}/include/Scripting/ScriptFieldSchema.h"
    "${PROJECT_SOURCE_DIR}/include/ECS/AnimationSettings.h"
    "${PROJECT_SOURCE_DIR}/include/ECS/EventBus.h"
    "${PROJECT_SOURCE_DIR}/include/ECS/DebugDrawSettings.h"
    "${PROJECT_SOURCE_DIR}/include/ECS/Entity.h"
    "${PROJECT_SOURCE_DIR}/include/ECS/MovementSettings.h"
    "${PROJECT_SOURCE_DIR}/include/ECS/OcclusionBuffer.h"
    "${PROJECT_SOURCE_DIR}/include/ECS/PhysicsSettings.h"
    "${PROJECT_SOURCE_DIR}/include/ECS/RenderSettings.h"
    "${PROJECT_SOURCE_DIR}/include/ECS/VisibilityRegistry.h"
    "${PROJECT_SOURCE_DIR}/include/ECS/Events/CollisionEvent.h"
    "${PROJECT_SOURCE_DIR}/include/ECS/Events/SceneRestoredEvent.h"
    "${PROJECT_SOURCE_DIR}/include/ECS/World.h"
    "${PROJECT_SOURCE_DIR}/include/ECS/WorldPosition.h"
    "${PROJECT_SOURCE_DIR}/include/ECS/Components/AnimationPlaybackComponent.h"
    "${PROJECT_SOURCE_DIR}/include/ECS/Components/AnimationSceneClipsComponent.h"
    "${PROJECT_SOURCE_DIR}/include/ECS/Components/CameraComponent.h"
    "${PROJECT_SOURCE_DIR}/include/ECS/Components/CameraControllerComponent.h"
    "${PROJECT_SOURCE_DIR}/include/ECS/Components/ColliderComponent.h"
    "${PROJECT_SOURCE_DIR}/include/ECS/Components/ContactStateComponent.h"
    "${PROJECT_SOURCE_DIR}/include/ECS/Components/HierarchyComponent.h"
    "${PROJECT_SOURCE_DIR}/include/ECS/Components/MeshRendererComponent.h"
    "${PROJECT_SOURCE_DIR}/include/ECS/Components/MovementComponent.h"
    "${PROJECT_SOURCE_DIR}/include/ECS/Components/PlayerControllerComponent.h"
    "${PROJECT_SOURCE_DIR}/include/ECS/Components/PrimitiveControlComponent.h"
    "${PROJECT_SOURCE_DIR}/include/ECS/Components/RigidbodyComponent.h"
    "${PROJECT_SOURCE_DIR}/include/ECS/Components/ScriptComponent.h"
    "${PROJECT_SOURCE_DIR}/include/ECS/Components/SkinnedMeshComponent.h"
    "${PROJECT_SOURCE_DIR}/include/ECS/Components/SocketAttachmentComponent.h"
    "${PROJECT_SOURCE_DIR}/include/ECS/Components/TagComponent.h"
    "${PROJECT_SOURCE_DIR}/include/ECS/Components/TransformComponent.h"
    "${PROJECT_SOURCE_DIR}/include/ECS/Systems/AnimationPlaybackSystem.h"
    "${PROJECT_SOURCE_DIR}/include/ECS/Systems/CameraControllerSystem.h"
    "${PROJECT_SOURCE_DIR}/include/ECS/Systems/DebugDrawControlSystem.h"
    "${PROJECT_SOURCE_DIR}/include/ECS/Systems/ISystem.h"
    "${PROJECT_SOURCE_DIR}/include/ECS/Systems/MovementSystem.h"
    "${PROJECT_SOURCE_DIR}/include/ECS/Systems/PhysicsSystem.h"
    "${PROJECT_SOURCE_DIR}/include/ECS/Systems/PlayerControllerSystem.h"
    "${PROJECT_SOURCE_DIR}/include/ECS/Systems/PrimitiveControlSystem.h"
    "${PROJECT_SOURCE_DIR}/include/ECS/Systems/RenderSystem.h"
    "${PROJECT_SOURCE_DIR}/include/ECS/Systems/SocketAttachmentSystem.h"
    "${PROJECT_SOURCE_DIR}/include/ECS/Systems/Rendering/ColliderDebugRenderer.h"
    "${PROJECT_SOURCE_DIR}/include/ECS/Systems/Rendering/RenderGeometryResolver.h"
    "${PROJECT_SOURCE_DIR}/include/ECS/Systems/Rendering/RenderJobRange.h"
    "${PROJECT_SOURCE_DIR}/include/ECS/Systems/Rendering/RenderMaterialResolver.h"
    VisibilityRegistry.cpp
    OcclusionBuffer.cpp
    World.cpp
    Components/AnimationPlaybackComponent.cpp
    Systems/AnimationPlaybackSystem.cpp
    Systems/CameraControllerSystem.cpp
    Systems/DebugDrawControlSystem.cpp
    Systems/MovementSystem.cpp
    Systems/JoltJobSystem.cpp
    Systems/JoltJobSystem.h
    Systems/PhysicsSystem.cpp
    Systems/PlayerControllerSystem.cpp
    Systems/PrimitiveControlSystem.cpp
    Systems/RenderSystem.cpp
    Systems/SocketAttachmentSystem.cpp
    Systems/Rendering/ColliderDebugRenderer.cpp
    Systems/Rendering/RenderGeometryResolver.cpp
    Systems/Rendering/RenderMaterialResolver.cpp
)
add_library(Nene::ECS ALIAS NeneECS)

target_compile_features(NeneECS PUBLIC cxx_std_20)
target_include_directories(NeneECS PUBLIC "${PROJECT_SOURCE_DIR}/include")
target_link_libraries(NeneECS
    PUBLIC Nene::Core Nene::GraphicsRuntime Nene::Animation EnTT::EnTT
    PRIVATE Nene::Input Nene::Loaders Jolt::Jolt enkiTS::enkiTS
)
