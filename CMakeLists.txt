cmake_minimum_required(VERSION 3.25)
project(ComposiaGlass VERSION 0.1.0 LANGUAGES CXX)

if(PROJECT_IS_TOP_LEVEL AND NOT DEFINED CMAKE_MSVC_RUNTIME_LIBRARY)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()
if(NOT TARGET Composia::Controls)
    find_package(Composia 0.4 CONFIG QUIET COMPONENTS Controls)
    if(NOT TARGET Composia::UI)
        include(FetchContent)
        FetchContent_Declare(composia
            GIT_REPOSITORY https://github.com/BehroozRezvani/Composia.git
            GIT_TAG c0cc037039e4a25ab414a8d75d3b6f2bd3847585
            GIT_SUBMODULES "")
        FetchContent_MakeAvailable(composia)
    endif()
endif()
if(NOT TARGET Composia::Controls)
    message(FATAL_ERROR "Build Composia 0.4 with COMPOSIA_BUILD_CONTROLS=ON.")
endif()

find_program(FXC fxc HINTS "$ENV{WindowsSdkDir}/bin/$ENV{WindowsSDKVersion}/x64" REQUIRED)
function(glass_shader entry profile)
    add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/${entry}.h"
        COMMAND "${FXC}" /nologo /WX /O3 /T ${profile} /E ${entry} /Vn ${entry}Code
            /Fh "${CMAKE_CURRENT_BINARY_DIR}/${entry}.h" "${CMAKE_CURRENT_SOURCE_DIR}/src/Glass.hlsl"
        DEPENDS src/Glass.hlsl VERBATIM)
endfunction()
glass_shader(vertex vs_5_0)
glass_shader(lens ps_5_0)

add_library(glass STATIC src/Glass.cpp vertex.h lens.h)
target_include_directories(glass PRIVATE "${CMAKE_CURRENT_BINARY_DIR}" PUBLIC src)
target_link_libraries(glass PUBLIC Composia::Controls)
target_compile_options(glass PRIVATE /W4 /utf-8)

option(GLASS_TESTS "Test the glass renderer" ${PROJECT_IS_TOP_LEVEL})
if(GLASS_TESTS)
    enable_testing()
    add_executable(glass-tests tests/Glass.cpp ${COMPOSIA_MANIFEST})
    target_link_libraries(glass-tests PRIVATE glass)
    target_compile_options(glass-tests PRIVATE /W4)
    add_test(NAME glass COMMAND glass-tests)
    add_test(NAME glass-warp COMMAND glass-tests --warp)
endif()
