# CMake reads the toolchain during project(). Keep explicit toolchains intact.
if(NOT CMAKE_TOOLCHAIN_FILE)
    if("$ENV{VCPKG_ROOT}" STREQUAL "")
        message(FATAL_ERROR
            "Set VCPKG_ROOT to the vcpkg installation directory or provide "
            "-DCMAKE_TOOLCHAIN_FILE=<path> before configuring NeneEngine."
        )
    endif()

    file(TO_CMAKE_PATH "$ENV{VCPKG_ROOT}/scripts/buildsystems/vcpkg.cmake" vcpkg_toolchain)
    if(NOT EXISTS "${vcpkg_toolchain}" OR IS_DIRECTORY "${vcpkg_toolchain}")
        message(FATAL_ERROR "Invalid VCPKG_ROOT. Expected a toolchain file at '${vcpkg_toolchain}'.")
    endif()
    set(CMAKE_TOOLCHAIN_FILE "${vcpkg_toolchain}" CACHE FILEPATH "CMake toolchain file" FORCE)
    unset(vcpkg_toolchain)
endif()

# The vcpkg toolchain resolves manifest features during project().
option(NENEENGINE_ENABLE_TRACY "Enable Tracy CPU profiling" ON)
option(NENEENGINE_ENABLE_RENDER_MARKERS "Enable RenderDoc/PIX render stage markers" ON)
if(NENEENGINE_ENABLE_TRACY)
    list(APPEND VCPKG_MANIFEST_FEATURES tracy)
    list(REMOVE_DUPLICATES VCPKG_MANIFEST_FEATURES)
else()
    set(VCPKG_MANIFEST_NO_DEFAULT_FEATURES ON)
    list(REMOVE_ITEM VCPKG_MANIFEST_FEATURES tracy)
endif()
