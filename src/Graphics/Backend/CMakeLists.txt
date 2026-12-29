add_library(NeneGraphics STATIC
    "${PROJECT_SOURCE_DIR}/include/Graphics/Backend/DiligentDX12Adapter.h"
    "${PROJECT_SOURCE_DIR}/include/Graphics/Backend/DiligentDX12DrawExecutor.h"
    "${PROJECT_SOURCE_DIR}/include/Graphics/Backend/DiligentDX12DrawPreparation.h"
    "${PROJECT_SOURCE_DIR}/include/Graphics/Backend/DiligentDX12FrameGeometry.h"
    "${PROJECT_SOURCE_DIR}/include/Graphics/Backend/DiligentDX12FrameSkinPalettes.h"
    "${PROJECT_SOURCE_DIR}/include/Graphics/Backend/DiligentDX12RenderTargets.h"
    "${PROJECT_SOURCE_DIR}/include/Graphics/Backend/DiligentDX12Resources.h"
    "${PROJECT_SOURCE_DIR}/include/Graphics/Backend/DiligentDX12ResourceStore.h"
    "${PROJECT_SOURCE_DIR}/include/Graphics/Backend/DiligentDX12SharedDevice.h"
    "${PROJECT_SOURCE_DIR}/include/Graphics/Backend/DiligentImGuiBackend.h"
    "${PROJECT_SOURCE_DIR}/include/Graphics/Backend/IImGuiBackend.h"
    DiligentDX12Adapter.cpp
    DiligentDX12DrawExecutor.cpp
    DiligentDX12DrawPreparation.cpp
    DiligentDX12FrameGeometry.cpp
    DiligentDX12FrameSkinPalettes.cpp
    DiligentDX12PipelineFactory.cpp
    DiligentDX12PipelineFactory.h
    DiligentDX12BuiltinShaders.h
    DiligentDX12RenderTargets.cpp
    DiligentDX12ResourceStore.cpp
    DiligentDX12ResourceUploader.cpp
    DiligentDX12ResourceUploader.h
    DiligentDX12SharedDevice.cpp
    DiligentDX12TextureViews.h
    DiligentImGuiBackend.cpp
)
add_library(Nene::Graphics ALIAS NeneGraphics)

target_compile_features(NeneGraphics PUBLIC cxx_std_20)
target_include_directories(NeneGraphics PUBLIC "${PROJECT_SOURCE_DIR}/include")
target_link_libraries(NeneGraphics
    PUBLIC Nene::GraphicsRuntime Diligent-Win32Platform Diligent-GraphicsEngineD3D12-shared
    PRIVATE Diligent-TextureLoader Diligent-Imgui
)

if(NENEENGINE_ENABLE_RENDER_MARKERS)
    target_compile_definitions(NeneGraphics PRIVATE NENEENGINE_ENABLE_RENDER_MARKERS)
endif()
