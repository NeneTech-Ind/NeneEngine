add_library(NeneScene STATIC
    "${PROJECT_SOURCE_DIR}/include/Scene/SceneSerializer.h"
    "${PROJECT_SOURCE_DIR}/include/Scene/RuntimeLevelLoader.h"
    "${PROJECT_SOURCE_DIR}/include/Scene/EntitySerializer.h"
    "${PROJECT_SOURCE_DIR}/include/Scene/Prefab/PrefabLibrary.h"
    "${PROJECT_SOURCE_DIR}/include/Scene/DemoScene.h"
    "${PROJECT_SOURCE_DIR}/include/Scene/Instantiation/ModelInstanceConfig.h"
    "${PROJECT_SOURCE_DIR}/include/Scene/Instantiation/ModelSpawner.h"
    "${PROJECT_SOURCE_DIR}/include/Scene/Instantiation/ModelSpawnManifest.h"
    SceneSerializer.cpp
    SceneFile.cpp
    RuntimeLevelLoader.cpp
    EntitySerializer.cpp
    Prefab/PrefabLibrary.cpp
    DemoScene.cpp
    Instantiation/ModelInstanceConfig.cpp
    Instantiation/ModelSpawner.cpp
    Instantiation/ModelSpawnManifest.cpp
)
add_library(Nene::Scene ALIAS NeneScene)

target_compile_features(NeneScene PUBLIC cxx_std_20)
target_include_directories(NeneScene PUBLIC "${PROJECT_SOURCE_DIR}/include")
target_link_libraries(NeneScene
    PUBLIC Nene::ECS nlohmann_json::nlohmann_json
    PRIVATE Nene::GraphicsRuntime Nene::Loaders
)
