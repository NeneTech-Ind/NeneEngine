set(NENEENGINE_OZZ_ANIMATION_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/external/ozz-animation")

if(NOT EXISTS "${NENEENGINE_OZZ_ANIMATION_ROOT}/CMakeLists.txt")
    message(FATAL_ERROR
        "The ozz-animation submodule is not initialized. Run: git submodule update --init --recursive")
endif()

block()
    set(BUILD_SHARED_LIBS OFF)
    set(ozz_build_tools OFF)
    set(ozz_build_samples OFF)
    set(ozz_build_howtos OFF)
    set(ozz_build_tests OFF)
    set(ozz_build_msvc_rt_dll ON)
    add_subdirectory("${NENEENGINE_OZZ_ANIMATION_ROOT}" EXCLUDE_FROM_ALL)
endblock()

install(FILES "${NENEENGINE_OZZ_ANIMATION_ROOT}/LICENSE.md"
    DESTINATION licenses/ozz-animation
    COMPONENT Runtime
)
