cmake_minimum_required(VERSION 3.25)
project(G3PadAdanos VERSION 1.0.0 LANGUAGES C CXX RC)

# Adanos is a 64-bit program, so the layer that runs inside it must be too.
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR "Configure for x64 (-A x64): Adanos is a 64-bit program.")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

# Every binary, SDL3.dll included, carries its own C runtime: nothing to install besides the folder.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

include(FetchContent)

# SDL: must be the same version as the SDL inside adanos.exe (or newer within 3.x).
set(G3PAD_SDL_VERSION 3.4.20)
FetchContent_Declare(SDL3
  URL https://github.com/libsdl-org/SDL/releases/download/release-${G3PAD_SDL_VERSION}/SDL3-${G3PAD_SDL_VERSION}.tar.gz
  URL_HASH SHA256=f3bb06f55bed9557227a700af2ea62e49497ebdf58037732a731a5fb3ef8581f
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
set(SDL_SHARED ON CACHE BOOL "" FORCE)
set(SDL_STATIC OFF CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_TESTS OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SDL_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(SDL3)

FetchContent_Declare(miniz
  URL https://github.com/richgel999/miniz/releases/download/3.0.2/miniz-3.0.2.zip
  URL_HASH SHA256=ada38db0b703a56d3dd6d57bf84a9c5d664921d870d8fea4db153979fb5332c5
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(miniz)

FetchContent_Declare(nlohmann_json_single
  URL https://github.com/nlohmann/json/releases/download/v3.12.0/json.hpp
  URL_HASH SHA256=aaf127c04cb31c406e5b04a63f1ae89369fccde6d8fa7cdda1ed4f32dfc5de63
  DOWNLOAD_NO_EXTRACT TRUE)
FetchContent_MakeAvailable(nlohmann_json_single)

# Ogg Vorbis decoder for Gothic 3's interface sounds (public domain).
FetchContent_Declare(stb_vorbis_single
  URL https://raw.githubusercontent.com/nothings/stb/033efa1bcb750136ac98e997d53833b758e0089b/stb_vorbis.c
  URL_HASH SHA256=97a8febc738e6a29fafc8d8bc557c7f17ad3db7ba6544485f59395cc6008b764
  DOWNLOAD_NO_EXTRACT TRUE)
FetchContent_MakeAvailable(stb_vorbis_single)

set(G3PAD_STATIC_CRT "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(G3PAD_DEFS WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE
  G3PAD_SDL_VERSION="${G3PAD_SDL_VERSION}" G3PAD_VERSION="${PROJECT_VERSION}")

# Logic and game data: no SDL, testable on their own.
add_library(g3pad_core STATIC
  src/common/log.cpp
  src/common/ini.cpp
  src/common/paths.cpp
  src/logic/pad.cpp
  src/logic/wheel_logic.cpp
  src/logic/config.cpp
  src/logic/keys.cpp
  src/logic/gamedata.cpp
  src/logic/live_slots.cpp
  src/logic/g3pak.cpp
  src/logic/g3images.cpp
  src/audio/ui_sounds.cpp
  ${miniz_SOURCE_DIR}/miniz.c
  ${stb_vorbis_single_SOURCE_DIR}/stb_vorbis.c)
target_include_directories(g3pad_core PUBLIC src ${miniz_SOURCE_DIR} ${nlohmann_json_single_SOURCE_DIR}
  ${stb_vorbis_single_SOURCE_DIR})
target_compile_definitions(g3pad_core PUBLIC ${G3PAD_DEFS})
set_property(TARGET g3pad_core PROPERTY MSVC_RUNTIME_LIBRARY ${G3PAD_STATIC_CRT})
target_compile_options(g3pad_core PRIVATE /W4 /utf-8)
# The two third-party C files are used as they are; their warnings are not ours to fix.
set_source_files_properties(${miniz_SOURCE_DIR}/miniz.c ${stb_vorbis_single_SOURCE_DIR}/stb_vorbis.c PROPERTIES
  COMPILE_OPTIONS "/wd4005;/wd4100;/wd4127;/wd4132;/wd4244;/wd4245;/wd4267;/wd4334;/wd4456;/wd4457;/wd4701;/wd4702;/wd4703;/wd4996")
target_link_libraries(g3pad_core PUBLIC shell32 ole32 windowscodecs xaudio2)

# Overlay: Direct2D on Direct3D 11, DirectComposition, live window capture (C++/WinRT); shared by the layer and tests.
add_library(g3pad_overlay STATIC src/overlay/wheel_renderer.cpp src/overlay/overlay.cpp src/overlay/scene_capture.cpp)
target_link_libraries(g3pad_overlay PUBLIC g3pad_core d2d1 dwrite d3d11 dxgi dxguid dcomp dwmapi windowscodecs windowsapp
  user32 gdi32)
set_property(TARGET g3pad_overlay PROPERTY MSVC_RUNTIME_LIBRARY ${G3PAD_STATIC_CRT})
target_compile_options(g3pad_overlay PRIVATE /W4 /utf-8)

# The layer: exports SDL_DYNAPI_entry, never links SDL3.lib (all SDL calls go through the table).
# Windows version information (Explorer's Properties > Details), and the launcher's icon.
function(g3pad_version_rc target description file icon)
  set(G3PAD_RC_DESC "${description}")
  set(G3PAD_RC_FILE "${file}")
  if(icon)
    set(G3PAD_RC_ICON "1 ICON \"${CMAKE_CURRENT_SOURCE_DIR}/res/G3PadAdanos.ico\"")
    set(G3PAD_RC_TYPE "VFT_APP")
  else()
    set(G3PAD_RC_ICON "")
    set(G3PAD_RC_TYPE "VFT_DLL")
  endif()
  configure_file(${CMAKE_CURRENT_SOURCE_DIR}/res/version.rc.in ${CMAKE_CURRENT_BINARY_DIR}/${target}.rc @ONLY)
  target_sources(${target} PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/${target}.rc)
endfunction()

add_library(G3PadLayer SHARED src/layer/layer.cpp)
g3pad_version_rc(G3PadLayer "Gothic 3 Gamepad for Adanos - controller layer" "G3PadLayer.dll" OFF)
target_include_directories(G3PadLayer PRIVATE ${sdl3_SOURCE_DIR}/include ${sdl3_SOURCE_DIR}/src/dynapi)
target_link_libraries(G3PadLayer PRIVATE g3pad_overlay user32)
set_property(TARGET G3PadLayer PROPERTY MSVC_RUNTIME_LIBRARY ${G3PAD_STATIC_CRT})
target_compile_options(G3PadLayer PRIVATE /W4 /utf-8)
add_dependencies(G3PadLayer SDL3-shared)

# Launcher.
add_executable(G3PadAdanos WIN32 src/launcher/launcher.cpp)
# The settings file is not shipped (an update must never overwrite it); the launcher writes this copy on the
# first start.
file(READ ${CMAKE_CURRENT_SOURCE_DIR}/G3PadAdanos.ini G3PAD_DEFAULT_INI)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/G3PadAdanos.ini)
configure_file(${CMAKE_CURRENT_SOURCE_DIR}/res/default_ini.h.in ${CMAKE_CURRENT_BINARY_DIR}/generated/default_ini.h @ONLY)
target_include_directories(G3PadAdanos PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/generated)
g3pad_version_rc(G3PadAdanos "Gothic 3 Gamepad for Adanos" "G3PadAdanos.exe" ON)
target_link_libraries(G3PadAdanos PRIVATE g3pad_core user32 comdlg32)
set_property(TARGET G3PadAdanos PROPERTY MSVC_RUNTIME_LIBRARY ${G3PAD_STATIC_CRT})
target_compile_options(G3PadAdanos PRIVATE /W4 /utf-8)

# Tests.
add_executable(g3pad_tests tests/tests.cpp)
target_link_libraries(g3pad_tests PRIVATE g3pad_overlay)
target_compile_definitions(g3pad_tests PRIVATE G3PAD_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
set_property(TARGET g3pad_tests PROPERTY MSVC_RUNTIME_LIBRARY ${G3PAD_STATIC_CRT})
target_compile_options(g3pad_tests PRIVATE /W4 /utf-8)

# Live check on the desktop: the overlay over a test window (GPU drawing, click-through, live blur).
add_executable(g3pad_live tests/live.cpp)
target_link_libraries(g3pad_live PRIVATE g3pad_overlay)
set_property(TARGET g3pad_live PROPERTY MSVC_RUNTIME_LIBRARY ${G3PAD_STATIC_CRT})
target_compile_options(g3pad_live PRIVATE /W4 /utf-8)

# A stand-in adanos.exe (exits at once) for checking how the launcher finds Adanos.
add_executable(g3pad_fake_adanos WIN32 tests/fake_adanos.cpp)
set_property(TARGET g3pad_fake_adanos PROPERTY MSVC_RUNTIME_LIBRARY ${G3PAD_STATIC_CRT})

add_executable(g3pad_smoke tests/smoke.cpp)
target_include_directories(g3pad_smoke PRIVATE ${sdl3_SOURCE_DIR}/include ${sdl3_SOURCE_DIR}/src/dynapi src)
target_compile_definitions(g3pad_smoke PRIVATE ${G3PAD_DEFS})
set_property(TARGET g3pad_smoke PROPERTY MSVC_RUNTIME_LIBRARY ${G3PAD_STATIC_CRT})
target_compile_options(g3pad_smoke PRIVATE /W4 /utf-8)
add_dependencies(g3pad_smoke G3PadLayer SDL3-shared)

# Ready-to-use folder build/dist/G3PadAdanos, rebuilt from scratch each time, and the release ZIP:
# cmake --build --preset release --target zip  ->  build/G3PadAdanos-<version>.zip
set(G3PAD_REPO ${CMAKE_CURRENT_SOURCE_DIR}/..)
set(G3PAD_DIST ${CMAKE_BINARY_DIR}/dist/G3PadAdanos)
add_custom_target(dist ALL
  COMMAND ${CMAKE_COMMAND} -E rm -rf ${G3PAD_DIST}
  COMMAND ${CMAKE_COMMAND} -E make_directory ${G3PAD_DIST}
  COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_FILE:G3PadAdanos> $<TARGET_FILE:G3PadLayer> $<TARGET_FILE:SDL3-shared> ${G3PAD_DIST}
  COMMAND ${CMAKE_COMMAND} -E copy ${G3PAD_REPO}/README.md ${G3PAD_REPO}/README.de.md ${G3PAD_REPO}/README.pl.md
    ${CMAKE_CURRENT_SOURCE_DIR}/THIRD_PARTY_NOTICES.txt ${G3PAD_DIST}
  COMMAND ${CMAKE_COMMAND} -E copy ${G3PAD_REPO}/LICENSE ${G3PAD_DIST}/LICENSE.txt
  COMMAND ${CMAKE_COMMAND} -E copy ${sdl3_SOURCE_DIR}/LICENSE.txt ${G3PAD_DIST}/SDL3-LICENSE.txt
  DEPENDS G3PadAdanos G3PadLayer SDL3-shared)
set(G3PAD_ZIP ${CMAKE_BINARY_DIR}/G3PadAdanos-${PROJECT_VERSION}.zip)
add_custom_target(zip
  COMMAND ${CMAKE_COMMAND} -E rm -f ${G3PAD_ZIP}
  COMMAND ${CMAKE_COMMAND} -E tar cf ${G3PAD_ZIP} --format=zip G3PadAdanos
  WORKING_DIRECTORY ${CMAKE_BINARY_DIR}/dist
  DEPENDS dist)
