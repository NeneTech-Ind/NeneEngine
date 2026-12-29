# vcpkg deploys each executable's direct and transitive imports at link time.
# Diligent loads the D3D12 backend dynamically, outside that import graph.
function(neneengine_deploy_render_runtime target)
    set(dlls "$<TARGET_FILE:Diligent-GraphicsEngineD3D12-shared>")
    if(NENEENGINE_ENABLE_RENDER_MARKERS)
        list(APPEND dlls "${DILIGENT_PIX_EVENT_RUNTIME_DLL_PATH}")
    endif()
    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different ${dlls} "$<TARGET_FILE_DIR:${target}>"
        VERBATIM
    )
endfunction()
