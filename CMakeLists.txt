cmake_minimum_required(VERSION 3.25)
project(ComposiaLiquidGlass VERSION 0.1.0 LANGUAGES CXX)

if(PROJECT_IS_TOP_LEVEL AND NOT DEFINED CMAKE_MSVC_RUNTIME_LIBRARY)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()
if(NOT TARGET Composia::Controls)
    if(NOT FETCHCONTENT_SOURCE_DIR_COMPOSIA)
        find_package(Composia 0.4 CONFIG QUIET COMPONENTS Controls)
    endif()
    if(NOT TARGET Composia::UI)
        include(FetchContent)
        FetchContent_Declare(composia
            GIT_REPOSITORY https://github.com/BehroozRezvani/Composia.git
            GIT_TAG 259a9cdc3fb835cdbee53fe36611e528fcc945ec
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

include(GNUInstallDirs)
add_library(ComposiaLiquidGlass STATIC
    src/Glass.cpp src/Physics.cpp vertex.h lens.h
    src/Backdrop.cpp src/Theme.cpp src/Drawing.cpp src/Motion.cpp
    src/Button.cpp src/Choice.cpp src/Range.cpp src/Tracks.cpp
    src/Progress.cpp src/TextBox.cpp src/List.cpp src/Picker.cpp src/Window.cpp)
add_library(Composia::LiquidGlass ALIAS ComposiaLiquidGlass)
set_target_properties(ComposiaLiquidGlass PROPERTIES EXPORT_NAME LiquidGlass DEBUG_POSTFIX d)
target_include_directories(ComposiaLiquidGlass
    PRIVATE "${CMAKE_CURRENT_BINARY_DIR}"
    PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
           $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
target_compile_features(ComposiaLiquidGlass PUBLIC cxx_std_23)
target_link_libraries(ComposiaLiquidGlass PUBLIC Composia::Controls PRIVATE dxguid dwmapi)
target_compile_options(ComposiaLiquidGlass PRIVATE /W4 /utf-8)

option(GLASS_GALLERY "Build the Vista prototype" ${PROJECT_IS_TOP_LEVEL})
if(GLASS_GALLERY)
    add_library(landscapes STATIC gallery/Controls.cpp gallery/Stage.cpp gallery/Menu.cpp gallery/Landscape.cpp gallery/Track.cpp)
    target_link_libraries(landscapes PUBLIC Composia::LiquidGlass PRIVATE dxguid)
    target_include_directories(landscapes PUBLIC gallery src)
    target_compile_options(landscapes PRIVATE /W4)
    add_executable(vista WIN32 gallery/main.cpp ${COMPOSIA_MANIFEST})
    target_link_libraries(vista PRIVATE landscapes)
endif()

option(GLASS_TESTS "Test the glass renderer" ${PROJECT_IS_TOP_LEVEL})
if(GLASS_TESTS)
    enable_testing()
    add_executable(theme-tests tests/Theme.cpp ${COMPOSIA_MANIFEST})
    target_link_libraries(theme-tests PRIVATE Composia::LiquidGlass)
    add_test(NAME theme COMMAND theme-tests)
    add_test(NAME theme-warp COMMAND theme-tests --warp)
    option(GLASS_DESKTOP_TESTS "Test partial paints and popups on an isolated desktop" OFF)
    if(GLASS_DESKTOP_TESTS)
        add_test(NAME theme-desktop COMMAND theme-tests --desktop)
        add_test(NAME theme-desktop-warp COMMAND theme-tests --desktop-warp)
        set_tests_properties(theme-desktop theme-desktop-warp PROPERTIES LABELS desktop RUN_SERIAL TRUE)
    endif()
    add_executable(glass-tests tests/Glass.cpp ${COMPOSIA_MANIFEST})
    target_link_libraries(glass-tests PRIVATE Composia::LiquidGlass)
    target_include_directories(glass-tests PRIVATE src)
    target_compile_options(glass-tests PRIVATE /W4)
    add_test(NAME glass COMMAND glass-tests)
    add_test(NAME glass-warp COMMAND glass-tests --warp)
    if(GLASS_GALLERY)
        add_executable(vista-tests tests/Gallery.cpp ${COMPOSIA_MANIFEST})
        target_link_libraries(vista-tests PRIVATE landscapes windowscodecs)
        target_compile_options(vista-tests PRIVATE /W4)
        add_test(NAME vista COMMAND vista-tests)
        add_test(NAME vista-warp COMMAND vista-tests --warp)
        if(GLASS_DESKTOP_TESTS)
            add_test(NAME controls-gallery COMMAND vista --controls --smoke)
            add_test(NAME controls-gallery-warp COMMAND vista --controls --smoke --warp)
            set_tests_properties(controls-gallery controls-gallery-warp PROPERTIES LABELS desktop RUN_SERIAL TRUE)
        endif()
    endif()
endif()
