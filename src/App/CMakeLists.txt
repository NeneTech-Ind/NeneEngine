target_sources(NeneRuntime PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/../../include/App/AppConfig.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../include/App/AppInputBindings.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../include/App/AppWindowContext.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../include/App/AppWindowContextFactory.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../include/App/AppRuntimeConfigService.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../include/App/AppSecondaryCameraFactory.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../include/App/AppWindowRuntimeService.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../include/App/AppRuntimeConfigPolicy.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../include/App/AppStartupConfig.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../include/App/DemoBootstrapRunner.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/AppConfig.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/AppInputBindings.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/AppWindowContextFactory.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/AppRuntimeConfigService.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/AppSecondaryCameraFactory.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/AppWindowRuntimeService.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/AppRuntimeConfigPolicy.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/AppStartupConfig.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/DemoBootstrapRunner.cpp"
)

# These services connect the runtime to the editor.
target_sources(NeneEngine PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/../../include/App/AppBootstrapService.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../include/App/AppFrameLoopService.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../include/App/NeneEngineApp.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/AppBootstrapService.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/AppFrameLoopService.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/NeneEngineApp.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/RunApplication.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/SplashScreen.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/SplashScreen.h"
)
