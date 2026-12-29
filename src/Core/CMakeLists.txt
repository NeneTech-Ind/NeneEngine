add_library(NeneCore STATIC
    "${PROJECT_SOURCE_DIR}/include/Core/CachedResource.h"
    "${PROJECT_SOURCE_DIR}/include/Core/Delegate.h"
    "${PROJECT_SOURCE_DIR}/include/Core/EASTLStdHash.h"
    "${PROJECT_SOURCE_DIR}/include/Core/GameTimer.h"
    "${PROJECT_SOURCE_DIR}/include/Core/JobSystem.h"
    "${PROJECT_SOURCE_DIR}/include/Core/JoltJobSystem.h"
    "${PROJECT_SOURCE_DIR}/include/Core/LogHistorySink.h"
    "${PROJECT_SOURCE_DIR}/include/Core/NeneLogger.h"
    "${PROJECT_SOURCE_DIR}/include/Core/PathResolver.h"
    "${PROJECT_SOURCE_DIR}/include/Core/Profiler.h"
    "${PROJECT_SOURCE_DIR}/include/Core/ResourceLoadQueue.h"
    "${PROJECT_SOURCE_DIR}/include/Core/ResourceManager.h"
    EASTLAllocator.cpp
    GameTimer.cpp
    JobSystem.cpp
    JoltJobSystem.cpp
    LogHistorySink.cpp
    NeneLogger.cpp
    PathResolver.cpp
    ResourceLoadQueue.cpp
    ResourceManager.cpp
)
add_library(Nene::Core ALIAS NeneCore)

target_compile_features(NeneCore PUBLIC cxx_std_20)
target_include_directories(NeneCore PUBLIC "${PROJECT_SOURCE_DIR}/include")
target_link_libraries(NeneCore
    PUBLIC EASTL Jolt::Jolt spdlog::spdlog
    PRIVATE enkiTS::enkiTS
)

if(NENEENGINE_ENABLE_TRACY)
    target_link_libraries(NeneCore PUBLIC Tracy::TracyClient)
    # Archives can preserve older header timestamps; changing the version must rebuild instrumented objects.
    target_compile_definitions(NeneCore PUBLIC
        NENEENGINE_ENABLE_TRACY
        NENEENGINE_TRACY_VERSION="${TRACY_VERSION_STRING}"
    )
endif()
