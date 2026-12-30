add_library(NenePlatform STATIC
    "${PROJECT_SOURCE_DIR}/include/Platform/IWindow.h"
    "${PROJECT_SOURCE_DIR}/include/Platform/Win32/Win32Window.h"
    Win32/Win32Window.cpp
)
add_library(Nene::Platform ALIAS NenePlatform)

target_compile_features(NenePlatform PUBLIC cxx_std_20)
target_include_directories(NenePlatform PUBLIC "${PROJECT_SOURCE_DIR}/include")
target_link_libraries(NenePlatform PUBLIC Nene::Core Nene::Input)
