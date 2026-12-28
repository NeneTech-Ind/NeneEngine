file(GLOB NENEENGINE_VCPKG_DEBUG_DLLS   "${NENEENGINE_VCPKG_ROOT_DIR}/debug/bin/*.dll")
file(GLOB NENEENGINE_VCPKG_RELEASE_DLLS "${NENEENGINE_VCPKG_ROOT_DIR}/bin/*.dll")
# Lua and Tracy are deployed from their imported targets for the active configuration.
list(FILTER NENEENGINE_VCPKG_DEBUG_DLLS EXCLUDE REGEX "/(lua|TracyClient)[.]dll$")
list(FILTER NENEENGINE_VCPKG_RELEASE_DLLS EXCLUDE REGEX "/(lua|TracyClient)[.]dll$")
list(FILTER NENEENGINE_VCPKG_DEBUG_DLLS EXCLUDE REGEX "/draco[.]dll$")
list(FILTER NENEENGINE_VCPKG_RELEASE_DLLS EXCLUDE REGEX "/draco[.]dll$")

set(NENEENGINE_VCPKG_RUNTIME_DLLS "${NENEENGINE_VCPKG_RELEASE_DLLS}")
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
    set(NENEENGINE_VCPKG_RUNTIME_DLLS "${NENEENGINE_VCPKG_DEBUG_DLLS}")
endif()

set(NENEENGINE_APP_DLLS)
if(NENEENGINE_ENABLE_RENDER_MARKERS)
    list(APPEND NENEENGINE_APP_DLLS "${DILIGENT_PIX_EVENT_RUNTIME_DLL_PATH}")
endif()
if(NENEENGINE_ENABLE_TRACY)
    list(APPEND NENEENGINE_APP_DLLS "$<TARGET_FILE:Tracy::TracyClient>")
endif()
get_target_property(NENEENGINE_LUA_LIBRARY_TYPE unofficial::lua::lua TYPE)
if(WIN32 AND NENEENGINE_LUA_LIBRARY_TYPE STREQUAL "SHARED_LIBRARY")
    list(APPEND NENEENGINE_APP_DLLS "$<TARGET_FILE:unofficial::lua::lua>")
endif()

function(neneengine_copy_runtime_dlls target)
    set(dlls ${NENEENGINE_VCPKG_RUNTIME_DLLS} ${ARGN})
    if(dlls)
        add_custom_command(TARGET ${target} POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                ${dlls} "$<TARGET_FILE_DIR:${target}>"
            COMMAND_EXPAND_LISTS VERBATIM
        )
    endif()
endfunction()

function(neneengine_deploy_app_runtime)
    neneengine_copy_runtime_dlls(NeneEngine ${NENEENGINE_APP_DLLS})
    if(COMMAND copy_required_dlls)
        copy_required_dlls(NeneEngine)
    else()
        message(WARNING "copy_required_dlls was not found; Diligent may not be configured correctly")
    endif()
endfunction()

function(neneengine_deploy_render_runtime target)
    set(dlls "$<TARGET_FILE:Diligent-GraphicsEngineD3D12-shared>" "$<TARGET_FILE:unofficial::lua::lua>")
    if(NENEENGINE_ENABLE_RENDER_MARKERS)
        list(APPEND dlls "${DILIGENT_PIX_EVENT_RUNTIME_DLL_PATH}")
    endif()
    neneengine_copy_runtime_dlls(${target} ${dlls})
endfunction()
