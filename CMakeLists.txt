# NeneEngine/CMakeList.txt : Top-level CMake project file, do global configuration

cmake_minimum_required(VERSION 3.30)

include(cmake/Bootstrap.cmake)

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

include(cmake/MsvcIncludes.cmake)
include(cmake/Diligent.cmake)
include(cmake/OzzAnimation.cmake)
include(cmake/Dependencies.cmake)
include(cmake/RuntimeDependencies.cmake)

find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(runtime_asset_validator "${PROJECT_SOURCE_DIR}/tools/validate_runtime_assets.py")

set(NENEENGINE_VENDOR "NeneTech Ind")
option(BUILD_TESTING "Build NeneEngine test targets" ON)
if(BUILD_TESTING)
    enable_testing()
else()
    # CTest can still discover tests from a previous configuration in this directory.
    file(REMOVE "${CMAKE_CURRENT_BINARY_DIR}/CTestTestfile.cmake")
endif()

if(NOT DEFINED CMAKE_CXX_SCAN_FOR_MODULES)
    set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
endif()

add_subdirectory("src")
if(BUILD_TESTING)
    add_subdirectory("tests")
endif()

set_property(DIRECTORY ${CMAKE_SOURCE_DIR} PROPERTY VS_STARTUP_PROJECT NeneEngine)

include(cmake/Packaging.cmake)
