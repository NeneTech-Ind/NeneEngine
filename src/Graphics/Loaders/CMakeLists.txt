add_library(NeneLoaders STATIC
    "${PROJECT_SOURCE_DIR}/include/Graphics/Loaders/AnimatedModelLoader.h"
    "${PROJECT_SOURCE_DIR}/include/Graphics/Loaders/AnimationStateMachineLoader.h"
    "${PROJECT_SOURCE_DIR}/include/Graphics/Loaders/MeshLoader.h"
    "${PROJECT_SOURCE_DIR}/include/Graphics/Loaders/ResourceLoaderRegistration.h"
    "${PROJECT_SOURCE_DIR}/include/Graphics/Loaders/ShaderLoader.h"
    "${PROJECT_SOURCE_DIR}/include/Graphics/Loaders/SkeletonLoader.h"
    "${PROJECT_SOURCE_DIR}/include/Graphics/Loaders/SkinnedModelLoader.h"
    "${PROJECT_SOURCE_DIR}/include/Graphics/Loaders/TextureLoader.h"
    AnimatedModelLoader.cpp
    AnimationClipLoader.cpp
    AnimationStateMachineLoader.cpp
    MeshImport.h
    MeshLoader.cpp
    ResourceLoaderRegistration.cpp
    ShaderLoader.cpp
    SkeletalImport.h
    SkeletonLoader.cpp
    SkinnedModelLoader.cpp
    StbImage.cpp
    TextureLoader.cpp
)
add_library(Nene::Loaders ALIAS NeneLoaders)

target_compile_features(NeneLoaders PUBLIC cxx_std_20)
target_include_directories(NeneLoaders
    PUBLIC "${PROJECT_SOURCE_DIR}/include"
    PRIVATE ${Stb_INCLUDE_DIR}
)
target_link_libraries(NeneLoaders
    PUBLIC Nene::Core Nene::Geometry Nene::Animation
    PRIVATE assimp::assimp nlohmann_json::nlohmann_json ozz_animation_offline
)
