add_library(NeneInput STATIC
    "${PROJECT_SOURCE_DIR}/include/Input/IInputHandler.h"
    "${PROJECT_SOURCE_DIR}/include/Input/InputActions.h"
    "${PROJECT_SOURCE_DIR}/include/Input/InputDevice.h"
    "${PROJECT_SOURCE_DIR}/include/Input/InputManager.h"
    "${PROJECT_SOURCE_DIR}/include/Input/KeyCode.h"
    "${PROJECT_SOURCE_DIR}/include/Input/KeyCodeStrings.h"
    InputDevice.cpp
    InputManager.cpp
    KeyCodeStrings.cpp
)
add_library(Nene::Input ALIAS NeneInput)

target_compile_features(NeneInput PUBLIC cxx_std_20)
target_include_directories(NeneInput PUBLIC "${PROJECT_SOURCE_DIR}/include")
target_link_libraries(NeneInput PUBLIC Nene::Core glm::glm)
