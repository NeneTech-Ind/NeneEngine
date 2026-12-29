add_library(NeneGeometry STATIC
    "${PROJECT_SOURCE_DIR}/include/Graphics/Runtime/GeometryBounds.h"
    "${PROJECT_SOURCE_DIR}/include/Graphics/Runtime/LocalAabb.h"
    "${PROJECT_SOURCE_DIR}/include/Graphics/Runtime/MeshSkinning.h"
    "${PROJECT_SOURCE_DIR}/include/Graphics/Runtime/RenderTypes.h"
    GeometryBounds.cpp
    MeshSkinning.cpp
)
add_library(Nene::Geometry ALIAS NeneGeometry)

target_compile_features(NeneGeometry PUBLIC cxx_std_20)
target_include_directories(NeneGeometry PUBLIC "${PROJECT_SOURCE_DIR}/include")
target_link_libraries(NeneGeometry PUBLIC Nene::Core glm::glm ozz_animation)

add_library(NeneAnimation STATIC
    "${PROJECT_SOURCE_DIR}/include/Graphics/Runtime/AnimationClip.h"
    "${PROJECT_SOURCE_DIR}/include/Graphics/Runtime/AnimationStateMachine.h"
    "${PROJECT_SOURCE_DIR}/include/Graphics/Runtime/ClipPlayer.h"
    "${PROJECT_SOURCE_DIR}/include/Graphics/Runtime/PoseBlend.h"
    "${PROJECT_SOURCE_DIR}/include/Graphics/Runtime/SkeletonPose.h"
    AnimationClip.cpp
    AnimationStateMachine.cpp
    ClipPlayer.cpp
    PoseBlend.cpp
    SkeletonPose.cpp
)
add_library(Nene::Animation ALIAS NeneAnimation)

target_compile_features(NeneAnimation PUBLIC cxx_std_20)
target_include_directories(NeneAnimation PUBLIC "${PROJECT_SOURCE_DIR}/include")
target_link_libraries(NeneAnimation PUBLIC Nene::Core ozz_animation)

add_library(NeneGraphicsRuntime STATIC
    "${PROJECT_SOURCE_DIR}/include/Graphics/Backend/IRenderAdapter.h"
    "${PROJECT_SOURCE_DIR}/include/Graphics/Backend/ScopedRenderDebugGroup.h"
    "${PROJECT_SOURCE_DIR}/src/Graphics/Backend/IRenderAdapter.cpp"
    "${PROJECT_SOURCE_DIR}/include/Graphics/Runtime/MeshRenderBinding.h"
    "${PROJECT_SOURCE_DIR}/include/Graphics/Runtime/SceneAssetResolver.h"
    SceneAssetResolver.cpp
)
add_library(Nene::GraphicsRuntime ALIAS NeneGraphicsRuntime)

target_compile_features(NeneGraphicsRuntime PUBLIC cxx_std_20)
target_include_directories(NeneGraphicsRuntime PUBLIC "${PROJECT_SOURCE_DIR}/include")
target_link_libraries(NeneGraphicsRuntime PUBLIC Nene::Core Nene::Geometry Nene::Loaders)
