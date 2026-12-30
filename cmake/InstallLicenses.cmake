function(neneengine_install_license source directory)
    if(NOT EXISTS "${source}")
        message(FATAL_ERROR "Missing library license: ${source}")
    endif()
    file(SIZE "${source}" size)
    if(size EQUAL 0)
        message(FATAL_ERROR "Empty library license: ${source}")
    endif()

    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${source}")
    get_filename_component(name "${source}" NAME)
    file(SHA256 "${source}" digest)
    string(APPEND license_manifest "${digest}  ${directory}/${name}\n")
    set(license_manifest "${license_manifest}" PARENT_SCOPE)
    install(FILES "${source}" DESTINATION "licenses/${directory}" COMPONENT Runtime)
endfunction()

set(license_manifest "")
neneengine_install_license("${NENEENGINE_IMGUI_DIR}/LICENSE.txt" imgui)
neneengine_install_license("${PROJECT_SOURCE_DIR}/packaging/licenses/imgui/ProggyClean-LICENSE.txt" imgui)
neneengine_install_license("${PROJECT_SOURCE_DIR}/packaging/licenses/imgui/Japanese-glyph-ranges.txt" imgui)
neneengine_install_license("${PROJECT_SOURCE_DIR}/external/imguizmo/LICENSE" imguizmo)
neneengine_install_license("${PROJECT_SOURCE_DIR}/packaging/licenses/imguizmo/ImGuizmo-source-LICENSE.txt" imguizmo)
neneengine_install_license("${NENEENGINE_OZZ_ANIMATION_ROOT}/LICENSE.md" ozz-animation)
if(NENEENGINE_ENABLE_RENDER_MARKERS)
    neneengine_install_license("${CMAKE_BINARY_DIR}/WinPixEventRuntime/license.txt" WinPixEventRuntime)
    neneengine_install_license("${CMAKE_BINARY_DIR}/WinPixEventRuntime/ThirdPartyNotices.txt" WinPixEventRuntime)
endif()

neneengine_install_license("${NENEENGINE_DILIGENT_ROOT}/License.txt" DiligentEngine)
foreach(path IN ITEMS
    DiligentCore/ThirdParty/DirectXShaderCompiler/LICENSE.TXT
    DiligentCore/ThirdParty/DirectXShaderCompiler/ThirdPartyNotices.txt
    DiligentCore/ThirdParty/GPUOpenShaderUtils/License.txt
    DiligentCore/ThirdParty/stb/stb_image_write_license.txt
    DiligentCore/ThirdParty/xxHash/LICENSE
    DiligentTools/ThirdParty/json/LICENSE.MIT
    DiligentTools/ThirdParty/libjpeg-9e/README
    DiligentTools/ThirdParty/libpng/LICENSE
    DiligentTools/ThirdParty/libtiff/COPYRIGHT
    DiligentTools/ThirdParty/stb/LICENSE
    DiligentTools/ThirdParty/zlib/LICENSE
)
    get_filename_component(directory "${path}" DIRECTORY)
    neneengine_install_license("${NENEENGINE_DILIGENT_ROOT}/${path}" "DiligentEngine/${directory}")
endforeach()

# Use installed ports, including transitive and header-only dependencies.
# SPDX metadata also identifies a port whose copyright file is missing.
set(share "${NENEENGINE_VCPKG_ROOT_DIR}/share")
file(GLOB port_files CONFIGURE_DEPENDS "${share}/*/copyright" "${share}/*/vcpkg.spdx.json")
if(NOT port_files)
    message(FATAL_ERROR "No vcpkg license metadata found in ${share}")
endif()
set(ports "")
foreach(path IN LISTS port_files)
    get_filename_component(directory "${path}" DIRECTORY)
    list(APPEND ports "${directory}")
endforeach()
list(REMOVE_DUPLICATES ports)
foreach(directory IN LISTS ports)
    get_filename_component(port "${directory}" NAME)
    string(TOLOWER "${port}" port)
    neneengine_install_license("${directory}/copyright" "vcpkg/${port}")
endforeach()

string(STRIP "${license_manifest}" license_manifest)
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/SHA256SUMS" CONTENT "@license_manifest@" @ONLY NEWLINE_STYLE LF)
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/SHA256SUMS" DESTINATION licenses COMPONENT Runtime)
