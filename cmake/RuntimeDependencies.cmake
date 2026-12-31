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

function(neneengine_stage_editor_runtime import_log)
    set(bin "${NENEENGINE_VCPKG_ROOT_DIR}/$<$<CONFIG:Debug>:debug/>bin")
    if(import_log)
        add_custom_command(TARGET NeneEngine POST_BUILD
            COMMAND "${Z_VCPKG_EXECUTABLE}" z-applocal
                "--target-binary=$<TARGET_FILE:NeneEngine>"
                "--installed-bin-dir=${bin}"
                "--copied-files-log=${import_log}"
            BYPRODUCTS "${import_log}"
            VERBATIM
        )
    endif()

    set(dlls "$<TARGET_FILE:Diligent-GraphicsEngineD3D12-shared>")
    if(TARGET Diligent-Archiver-shared)
        list(APPEND dlls "$<TARGET_FILE:Diligent-Archiver-shared>")
    endif()
    if(D3D_COMPILER_PATH)
        list(APPEND dlls "${D3D_COMPILER_PATH}")
    endif()
    if(NENEENGINE_ENABLE_RENDER_MARKERS)
        list(APPEND dlls "${DILIGENT_PIX_EVENT_RUNTIME_DLL_PATH}")
    endif()

    # Run independently of linking so a missing DLL is repaired on a no-op build.
    add_custom_target(NeneEngineRuntime
        COMMAND "${CMAKE_COMMAND}"
            "-Ddestination=$<TARGET_FILE_DIR:NeneEngine>"
            "-Ddlls=${dlls}"
            "-Dimport_log=${import_log}"
            "-Dbin=${bin}"
            -P "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/StageEditorRuntime.cmake"
        DEPENDS ${dlls}
        VERBATIM
    )
    add_dependencies(NeneEngine NeneEngineRuntime)
endfunction()
