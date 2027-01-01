cmake_minimum_required(VERSION 3.20)
project(OctoWarp VERSION 1.0.14 LANGUAGES CXX)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
# With ccache installed, files that were compiled before are not compiled again.
find_program(CCACHE ccache)
mark_as_advanced(CCACHE)
if(CCACHE AND NOT MSVC AND NOT DEFINED CMAKE_CXX_COMPILER_LAUNCHER)
  set(CMAKE_CXX_COMPILER_LAUNCHER ${CMAKE_COMMAND} -E env CCACHE_SLOPPINESS=pch_defines,time_macros,include_file_mtime,include_file_ctime ${CCACHE})
  if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    add_compile_options(-fpch-preprocess) # lets ccache see into the precompiled headers
  endif()
endif()
find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets Concurrent Network Svg Qml OpenGL OpenGLWidgets)
find_package(PkgConfig REQUIRED)
pkg_check_modules(ZIP REQUIRED IMPORTED_TARGET libzip)
pkg_check_modules(SDL REQUIRED IMPORTED_TARGET sdl3)
pkg_check_modules(SNDFILE REQUIRED IMPORTED_TARGET sndfile)
pkg_check_modules(VPX REQUIRED IMPORTED_TARGET vpx)
pkg_check_modules(OPUS REQUIRED IMPORTED_TARGET opus)
add_executable(octowarp WIN32
  src/main.cpp
  src/base/addons.cpp src/base/korean.cpp src/base/lang.cpp
  src/ui/colorpicker.cpp src/ui/ui.cpp
  src/project/folder.cpp src/project/git.cpp src/project/merge.cpp src/project/project.cpp
  src/drawing/fonts.cpp src/drawing/pathdata.cpp src/drawing/svgexport.cpp src/drawing/svgimport.cpp src/drawing/vector.cpp
  src/runtime/audio.cpp src/runtime/compiler.cpp src/runtime/effects.cpp src/runtime/extensions.cpp src/runtime/gamepad.cpp
    src/runtime/monitors.cpp src/runtime/nativeassets.cpp src/runtime/nativejson.cpp
    src/runtime/nativelooks.cpp src/runtime/natives.cpp src/runtime/prims.cpp src/runtime/render.cpp
    src/runtime/tables.cpp src/runtime/targets.cpp src/runtime/value.cpp src/runtime/vm.cpp
    src/runtime/video.cpp src/runtime/vmproject.cpp src/runtime/web.cpp
  src/blocks/blockedit.cpp src/blocks/blockinputs.cpp src/blocks/blocktools.cpp src/blocks/blockview.cpp
    src/blocks/nativespecs.cpp src/blocks/outline.cpp src/blocks/palette.cpp src/blocks/specs.cpp src/blocks/workspace.cpp
    src/blocks/workspacemenus.cpp src/blocks/workspacemouse.cpp src/blocks/workspacepaint.cpp
  src/stage/gpu.cpp src/stage/stage.cpp
  src/costumes/canvas.cpp src/costumes/canvasactions.cpp src/costumes/canvasmouse.cpp src/costumes/canvaspaint.cpp
    src/costumes/canvaspoints.cpp src/costumes/layers.cpp src/costumes/linewidths.cpp src/costumes/paint.cpp
    src/costumes/strokes.cpp src/costumes/vectortools.cpp
  src/editor/addonsdialog.cpp src/editor/arrange.cpp src/editor/assets.cpp src/editor/backpack.cpp src/editor/blockdialog.cpp
    src/editor/costumebatch.cpp src/editor/download.cpp src/editor/editor.cpp src/editor/extensionlibrary.cpp
    src/editor/fonts.cpp src/editor/gamepad.cpp src/editor/git.cpp src/editor/layout.cpp
    src/editor/projectdata.cpp src/editor/recorder.cpp src/editor/recovery.cpp src/editor/scriptlist.cpp src/editor/settings.cpp src/editor/sounds.cpp src/editor/tableeditor.cpp
    src/editor/tilelist.cpp src/editor/update.cpp src/editor/variables.cpp src/editor/video.cpp)
target_include_directories(octowarp PRIVATE src)
set_source_files_properties(src/editor/update.cpp PROPERTIES COMPILE_DEFINITIONS OCTOWARP_VERSION="${PROJECT_VERSION}")
# The headers of Qt take most of the time, so they are compiled only once.
option(OCTOWARP_PRECOMPILE "Precompile the common headers" ON)
if(OCTOWARP_PRECOMPILE)
  target_precompile_headers(octowarp PRIVATE <QtWidgets> <QtConcurrent> <functional> <memory> <cmath> <zip.h>)
endif()
if(WIN32)
  enable_language(RC)
  target_sources(octowarp PRIVATE resources/octowarp.rc)
  target_compile_definitions(octowarp PRIVATE _USE_MATH_DEFINES NOMINMAX)
endif()
if(APPLE)
  # packaging/package-macos.sh turns this into OctoWarp.app.
  set_target_properties(octowarp PROPERTIES MACOSX_BUNDLE ON MACOSX_BUNDLE_BUNDLE_NAME OctoWarp
    MACOSX_BUNDLE_GUI_IDENTIFIER io.github.finalbosshabitat.octowarp MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION}
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION})
endif()
if(MSVC)
  target_compile_options(octowarp PRIVATE /utf-8 /Zc:__cplusplus /permissive- /bigobj)
endif()
qt_add_resources(octowarp assets PREFIX "/" BASE resources
  FILES resources/check.svg resources/down.svg resources/addons.json
    resources/fonts/OctoWarpSans.ttf resources/fonts/SourceSerifPro.otf resources/fonts/Handlee.ttf resources/fonts/Knewave.ttf
    resources/fonts/Griffy.ttf resources/fonts/Grand9KPixel.ttf resources/fonts/ScratchSavers.ttf)
target_link_libraries(octowarp PRIVATE Qt6::Widgets Qt6::Concurrent Qt6::Network Qt6::Svg Qt6::Qml Qt6::OpenGL Qt6::OpenGLWidgets
  PkgConfig::ZIP PkgConfig::SDL PkgConfig::SNDFILE PkgConfig::VPX PkgConfig::OPUS)
install(TARGETS octowarp BUNDLE DESTINATION .)
enable_testing()
find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND)
  add_test(NAME roundtrip COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test.py $<TARGET_FILE:octowarp>)
endif()
