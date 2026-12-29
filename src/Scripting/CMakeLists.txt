add_library(NeneScripting STATIC
    # ScriptSystem invokes Lua and belongs on the scripting side of the ECS boundary.
    "${PROJECT_SOURCE_DIR}/include/ECS/Systems/ScriptSystem.h"
    "${PROJECT_SOURCE_DIR}/src/ECS/Systems/ScriptSystem.cpp"
    "${PROJECT_SOURCE_DIR}/include/Scripting/Bindings/BehaviourBindings.h"
    "${PROJECT_SOURCE_DIR}/include/Scripting/LuaBehaviour.h"
    "${PROJECT_SOURCE_DIR}/include/Scripting/LuaInstructionLimit.h"
    "${PROJECT_SOURCE_DIR}/include/Scripting/ScriptBehaviour.h"
    "${PROJECT_SOURCE_DIR}/include/Scripting/ScriptEngine.h"
    "${PROJECT_SOURCE_DIR}/include/Scripting/ScriptExecutionContext.h"
    "${PROJECT_SOURCE_DIR}/include/Scripting/ScriptFieldSchema.h"
    "${PROJECT_SOURCE_DIR}/include/Scripting/ScriptReloadJob.h"
    "${PROJECT_SOURCE_DIR}/include/Scripting/Bindings/EntityBindings.h"
    "${PROJECT_SOURCE_DIR}/include/Scripting/Bindings/InputBindings.h"
    "${PROJECT_SOURCE_DIR}/include/Scripting/Bindings/LogBindings.h"
    "${PROJECT_SOURCE_DIR}/include/Scripting/Bindings/VectorBindings.h"
    "${PROJECT_SOURCE_DIR}/include/Scripting/Bindings/WorldBindings.h"
    "${PROJECT_SOURCE_DIR}/include/Scripting/Bindings/ScriptEntity.h"
    Bindings/EntityBindings.cpp
    Bindings/BehaviourBindings.cpp
    ScriptEngine.cpp
    ScriptReloadJob.cpp
    LuaBehaviour.cpp
    LuaInstructionLimit.cpp
    Bindings/InputBindings.cpp
    Bindings/LogBindings.cpp
    Bindings/VectorBindings.cpp
    Bindings/WorldBindings.cpp
    Bindings/ScriptEntity.cpp
)
add_library(Nene::Scripting ALIAS NeneScripting)

target_compile_features(NeneScripting PUBLIC cxx_std_20)
target_include_directories(NeneScripting PUBLIC "${PROJECT_SOURCE_DIR}/include")
target_link_libraries(NeneScripting
    PUBLIC Nene::ECS unofficial::lua::lua sol2::sol2
    PRIVATE Nene::Scene Nene::Input
)
