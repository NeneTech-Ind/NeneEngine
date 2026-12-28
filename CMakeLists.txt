# NeneEngine/CMakeList.txt : Top-level CMake project file, do global configuration

cmake_minimum_required(VERSION 3.30)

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

project(
    NeneEngine
    VERSION 1.3.0
    DESCRIPTION "Game engine"
    LANGUAGES CXX C
)

set(CMAKE_CXX_STANDARD          20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS        OFF)

function(neneengine_set_default_option option_name option_value description)
    if(NOT DEFINED ${option_name})
        set(${option_name} ${option_value} CACHE BOOL ${description})
    endif()
endfunction()

function(neneengine_try_set_python3_executable candidate_path)
    if(Python3_EXECUTABLE AND EXISTS "${Python3_EXECUTABLE}")
        return()
    endif()

    if(EXISTS "${candidate_path}")
        set(Python3_EXECUTABLE "${candidate_path}" CACHE FILEPATH "Python 3 interpreter" FORCE)
    endif()
endfunction()

if(WIN32 AND NOT (Python3_EXECUTABLE AND EXISTS "${Python3_EXECUTABLE}"))
    file(GLOB NENEENGINE_PYTHON3_CANDIDATES "$ENV{LOCALAPPDATA}/Programs/Python/Python3*/python.exe")
    list(SORT NENEENGINE_PYTHON3_CANDIDATES COMPARE NATURAL ORDER DESCENDING)

    foreach(candidate IN LISTS NENEENGINE_PYTHON3_CANDIDATES)
        neneengine_try_set_python3_executable("${candidate}")
    endforeach()
endif()

if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
    if(NOT DEFINED ENV{VCPKG_ROOT} OR "$ENV{VCPKG_ROOT}" STREQUAL "")
        message(FATAL_ERROR
            "VCPKG_ROOT is not set and CMAKE_TOOLCHAIN_FILE was not provided.\n"
            "Configure the project with vcpkg, for example:\n"
            "  set VCPKG_ROOT=C:/path/to/vcpkg\n"
            "  cmake --preset x64-debug"
        )
    endif()

    if(NOT EXISTS "$ENV{VCPKG_ROOT}/scripts/buildsystems/vcpkg.cmake")
        message(FATAL_ERROR
            "VCPKG_ROOT is set to '$ENV{VCPKG_ROOT}', but the vcpkg toolchain file was not found.\n"
            "Expected:\n"
            "  $ENV{VCPKG_ROOT}/scripts/buildsystems/vcpkg.cmake"
        )
    endif()
endif()

include(cmake/Diligent.cmake)
include(cmake/OzzAnimation.cmake)
include(cmake/Dependencies.cmake)

set(NENEENGINE_VENDOR "NeneTech Ind")
option(BUILD_TESTING "Build NeneEngine test targets" ON)
if(BUILD_TESTING)
    enable_testing()
else()
    # CTest can still discover tests from a previous configuration in this directory.
    file(REMOVE "${CMAKE_CURRENT_BINARY_DIR}/CTestTestfile.cmake")
endif()

add_subdirectory("src")
if(BUILD_TESTING)
    add_subdirectory("tests")
endif()

set_property(DIRECTORY ${CMAKE_SOURCE_DIR} PROPERTY VS_STARTUP_PROJECT NeneEngine)

set(CPACK_GENERATOR ZIP)
set(CPACK_VERBATIM_VARIABLES ON)
set(CPACK_PACKAGE_NAME "${PROJECT_NAME}")
set(CPACK_PACKAGE_VENDOR "${NENEENGINE_VENDOR}")
set(CPACK_PACKAGE_FILE_NAME "${PROJECT_NAME}-${PROJECT_VERSION}-win64")
set(CPACK_PACKAGE_DIRECTORY "${CMAKE_SOURCE_DIR}/out/package")
set(CPACK_ARCHIVE_COMPONENT_INSTALL ON)
set(CPACK_COMPONENTS_ALL Runtime)
set(CPACK_COMPONENTS_GROUPING ALL_COMPONENTS_IN_ONE)
if(WIN32 AND MSVC AND CMAKE_BUILD_TYPE STREQUAL "RelWithDebInfo")
    list(APPEND CPACK_COMPONENTS_ALL Symbols)
    set(CPACK_COMPONENTS_GROUPING IGNORE)
    set(CPACK_ARCHIVE_RUNTIME_FILE_NAME "${CPACK_PACKAGE_FILE_NAME}")
    set(CPACK_ARCHIVE_SYMBOLS_FILE_NAME "${CPACK_PACKAGE_FILE_NAME}-symbols")
endif()
set(CPACK_COMPONENT_INCLUDE_TOPLEVEL_DIRECTORY ON)
include(CPack)
