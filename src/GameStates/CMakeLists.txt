add_library(NeneGameStates STATIC
    "${CMAKE_CURRENT_SOURCE_DIR}/../../include/GameStates/GameStateMachine.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../include/GameStates/IGameState.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../include/GameStates/PauseState.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../include/GameStates/PlayState.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/GameStateMachine.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/PauseState.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/PlayState.cpp"
)
add_library(Nene::GameStates ALIAS NeneGameStates)

target_compile_features(NeneGameStates PUBLIC cxx_std_20)
target_include_directories(NeneGameStates PUBLIC "${PROJECT_SOURCE_DIR}/include")
target_link_libraries(NeneGameStates
    PUBLIC Nene::EASTL
    PRIVATE Nene::Core Nene::ECS Nene::Input
)
