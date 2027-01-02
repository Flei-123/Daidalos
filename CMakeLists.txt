# Daidalos -- CMake build. Mirrors build.sh layer by layer; build.sh stays the
# reference (it runs the leak tests), this file exists so an IDE or a package
# manager can build the engine without reading a shell script.
#
#   cmake -B build-cmake -DTALOS_DIR=../talos -DAULOS_DIR=../aulos -DMNEMOSYNE_DIR=../mnemosyne
#   cmake --build build-cmake -j
#   ctest --test-dir build-cmake
#
# Every sibling library is optional; missing ones are skipped the same way
# build.sh skips them.
cmake_minimum_required(VERSION 3.16)
project(Daidalos LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

set(TALOS_DIR     "${CMAKE_SOURCE_DIR}/../talos"     CACHE PATH "Talos checkout (built: build/libtalos.a)")
set(AULOS_DIR     "${CMAKE_SOURCE_DIR}/../aulos"     CACHE PATH "Aulos checkout (built: build/libaulos.a)")
set(MNEMOSYNE_DIR "${CMAKE_SOURCE_DIR}/../mnemosyne" CACHE PATH "Mnemosyne checkout (sources compiled in)")
option(DAI_WITH_VULKAN "Build the Vulkan renderer, editor and examples" ON)

set(DAI_FLAGS -fno-rtti -fno-exceptions -ffp-contract=fast -Wall -Wno-unused-parameter
              -mavx2 -mbmi -mpopcnt -mlzcnt -mf16c -mfma -mfpmath=sse)
find_package(Threads REQUIRED)
find_package(Python3 REQUIRED COMPONENTS Interpreter)

# Which files belong to which part: tools/sources.txt, the list the build
# scripts use as well. dai_sources(<variable> <group>...)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS tools/sources.txt)
function(dai_sources out)
  execute_process(COMMAND ${Python3_EXECUTABLE} tools/check_sources.py --files ${ARGN}
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR} OUTPUT_VARIABLE files RESULT_VARIABLE failed
    OUTPUT_STRIP_TRAILING_WHITESPACE)
  if(failed)
    message(FATAL_ERROR "tools/check_sources.py --files ${ARGN}")
  endif()
  string(REPLACE "\n" ";" files "${files}")
  set(${out} ${files} PARENT_SCOPE)
endfunction()

# ---- core: engine + physics backends + scene/editor/document layers -----------
set(HAVE_TALOS OFF)
if(EXISTS "${TALOS_DIR}/TalC/talos.h" AND EXISTS "${TALOS_DIR}/build/libtalos.a")
  set(HAVE_TALOS ON)
endif()
set(HAVE_AULOS OFF)
if(EXISTS "${AULOS_DIR}/include" AND EXISTS "${AULOS_DIR}/build/libaulos.a")
  set(HAVE_AULOS ON)
endif()
message(STATUS "Talos: ${HAVE_TALOS}  Aulos: ${HAVE_AULOS}")

dai_sources(CORE_SOURCES sim audio document material nav)
dai_sources(NAV_SOURCES nav)
# No fused multiply-add: a path is the same on every machine.
set_source_files_properties(${NAV_SOURCES} PROPERTIES COMPILE_OPTIONS -ffp-contract=off)
add_library(daidalos STATIC ${CORE_SOURCES})
target_include_directories(daidalos PUBLIC include PRIVATE src)
target_compile_options(daidalos PRIVATE ${DAI_FLAGS})
target_link_libraries(daidalos PUBLIC Threads::Threads m)

# dai_engine.cpp is compiled WITHOUT the Talos include path on purpose (leak
# test, see build.sh). Only the backend file sees talos.h.
if(HAVE_TALOS)
  dai_sources(TALOS_SOURCES talos)
  add_library(daidalos_talos OBJECT ${TALOS_SOURCES})
  target_include_directories(daidalos_talos PRIVATE include src "${TALOS_DIR}/TalC")
  target_compile_options(daidalos_talos PRIVATE ${DAI_FLAGS})
  target_sources(daidalos PRIVATE $<TARGET_OBJECTS:daidalos_talos>)
  target_link_libraries(daidalos PUBLIC "${TALOS_DIR}/build/libtalos.a")
else()
  target_compile_definitions(daidalos PRIVATE DAI_NO_TALOS)
endif()

if(HAVE_AULOS)
  target_include_directories(daidalos PRIVATE "${AULOS_DIR}/include")
  target_link_libraries(daidalos PUBLIC "${AULOS_DIR}/build/libaulos.a")
else()
  target_compile_definitions(daidalos PRIVATE DAI_NO_AUDIO)
endif()

# ---- editor: optional, on top of the core; nothing below may reference it ------
dai_sources(EDITOR_SOURCES editor zip)
add_library(daidalos_editor STATIC ${EDITOR_SOURCES})
target_include_directories(daidalos_editor PUBLIC include PRIVATE src)
target_compile_options(daidalos_editor PRIVATE ${DAI_FLAGS})
target_link_libraries(daidalos_editor PUBLIC daidalos)

# ---- tests that need no renderer ----------------------------------------------
enable_testing()
function(dai_test name)
  add_executable(${name} ${ARGN})
  target_include_directories(${name} PRIVATE include src)
  target_compile_options(${name} PRIVATE ${DAI_FLAGS})
  target_link_libraries(${name} PRIVATE daidalos)
  add_test(NAME ${name} COMMAND ${name})
endfunction()
dai_test(test_daidalos tests/test_daidalos.cpp)
dai_test(test_merge    tests/test_merge.cpp)
dai_test(test_save     tests/test_save.cpp)
dai_test(test_input    tests/test_input.cpp)
dai_test(test_nav      tests/test_nav.cpp)
dai_test(test_gamepad  tests/test_gamepad.cpp src/game/gamepad.cpp src/game/gamepad_xinput.cpp src/game/gamepad_evdev.cpp)
target_include_directories(test_gamepad PRIVATE src/game)
dai_sources(NET_SOURCES net)
dai_test(test_net      tests/test_net.cpp ${NET_SOURCES})
if(WIN32)
  target_link_libraries(test_net PRIVATE ws2_32)
endif()
dai_test(test_float    tests/test_float.cpp src/game/float/float.cpp)
target_include_directories(test_float PRIVATE src src/game)
dai_test(test_figure   tests/test_figure.cpp src/figure/rig.cpp src/figure/gait.cpp)
target_include_directories(test_figure PRIVATE src)
dai_test(test_secondary tests/test_secondary.cpp src/figure/rig.cpp src/figure/spring.cpp src/figure/inertial.cpp src/figure/lean.cpp)
target_include_directories(test_secondary PRIVATE src)
dai_test(test_tentacle tests/test_tentacle.cpp src/figure/tentacle.cpp src/figure/tentacle_shapes.cpp
                       src/figure/tentacle_solve.cpp src/figure/solids.cpp)
target_include_directories(test_tentacle PRIVATE src)
dai_test(test_solids   tests/test_solids.cpp)
dai_test(test_editor   tests/test_editor.cpp)
dai_test(test_editor_live tests/test_editor_live.cpp)
dai_test(test_doc      tests/test_doc.cpp)
dai_test(test_doc_outline tests/test_doc_outline.cpp)
dai_test(test_play     tests/test_play.cpp)
dai_test(test_cam      tests/test_cam.cpp)
dai_test(test_image    tests/test_image.cpp src/dai_inflate.cpp src/dai_png_read.cpp src/dai_jpeg.cpp)
dai_test(test_deflate  tests/test_deflate.cpp src/dai_image.cpp src/dai_deflate.cpp src/dai_inflate.cpp src/dai_png_read.cpp src/dai_jpeg.cpp)
dai_sources(DAI_FONT_SOURCES font)
dai_test(test_font     tests/test_font.cpp ${DAI_FONT_SOURCES})
dai_test(test_svg      tests/test_svg.cpp src/dai_svg.cpp src/dai_icons.cpp)
dai_test(test_project  tests/test_project.cpp)
dai_test(test_land     tests/test_land.cpp src/land/heightmap.cpp src/land/scatter_rules.cpp src/land/sky_stops.cpp src/game/glow_plate.cpp)
dai_test(test_film     tests/test_film.cpp src/film/words.cpp src/film/time_value.cpp src/film/parse.cpp
                       src/film/parse_tracks.cpp src/film/parse_media.cpp src/film/parse_video.cpp src/film/curve.cpp
                       src/film/pixels.cpp src/film/video_time.cpp src/film/display_size.cpp
                       src/film/title/parse_title.cpp src/film/direction/parse_direction.cpp
                       src/film/direction/vocabulary.cpp src/film/direction/light_styles.cpp)
target_include_directories(test_film PRIVATE src/film)
dai_test(test_between  tests/test_between.cpp src/game/between/blend.cpp)
target_include_directories(test_between PRIVATE src/game)
dai_test(test_film_direction tests/test_film_direction.cpp src/film/direction/composition.cpp
                       src/film/direction/solver.cpp src/film/direction/sight.cpp src/film/direction/motion.cpp
                       src/film/direction/vocabulary.cpp src/film/direction/light_styles.cpp src/film/shake.cpp)
target_include_directories(test_film_direction PRIVATE src/film src/game)
dai_test(test_titles   tests/test_titles.cpp src/film/words.cpp src/film/time_value.cpp src/film/parse.cpp
                       src/film/parse_tracks.cpp src/film/parse_media.cpp src/film/parse_video.cpp src/film/curve.cpp
                       src/film/pixels.cpp src/film/check_titles.cpp src/film/title/parse_title.cpp
                       src/film/title/font_cache.cpp src/film/title/layout.cpp src/film/title/motion.cpp
                       src/film/title/mask.cpp src/film/title/paint.cpp ${DAI_FONT_SOURCES}
                       src/film/direction/parse_direction.cpp src/film/direction/vocabulary.cpp
                       src/film/direction/light_styles.cpp)
target_include_directories(test_titles PRIVATE src/film)
foreach(t test_editor test_editor_live test_play test_cam)
  target_link_libraries(${t} PRIVATE daidalos_editor)
endforeach()
if(HAVE_TALOS)
  dai_test(test_talos tests/test_talos.cpp)
endif()

add_executable(hello_daidalos examples/hello_daidalos.cpp)
target_link_libraries(hello_daidalos PRIVATE daidalos)
target_compile_options(hello_daidalos PRIVATE ${DAI_FLAGS})

# ---- textures: baker and GPU formats, shared by the renderer and the modelling core
dai_sources(GPUTEX_SOURCES gputex)
add_library(daidalos_gputex OBJECT ${GPUTEX_SOURCES})
target_include_directories(daidalos_gputex PRIVATE include src)
target_compile_options(daidalos_gputex PRIVATE ${DAI_FLAGS})
dai_sources(DAITEX_SOURCES daitex)
add_library(daidalos_daitex OBJECT ${DAITEX_SOURCES})
target_include_directories(daidalos_daitex PRIVATE include src)
# No fused multiply-add: a graph bakes to the same bits on every machine.
target_compile_options(daidalos_daitex PRIVATE ${DAI_FLAGS} -ffp-contract=off)

# ---- modelling core: recipe -> mesh -> textures -> glTF, no renderer -------------
dai_sources(LIGHT_SOURCES light light_bake)
set_source_files_properties(${LIGHT_SOURCES} PROPERTIES COMPILE_OPTIONS -ffp-contract=off)
dai_sources(MODEL_SOURCES modelling modelling_vendor human motion light light_bake assetlib material media zip hdr json_write font)
add_library(daidalos_model STATIC ${MODEL_SOURCES}
  $<TARGET_OBJECTS:daidalos_daitex> $<TARGET_OBJECTS:daidalos_gputex>)
target_include_directories(daidalos_model PUBLIC include
  PRIVATE src thirdparty/meshoptimizer thirdparty/xatlas)
# xatlas single threaded: its scheduler would make the output depend on timing.
target_compile_definitions(daidalos_model PRIVATE XA_MULTITHREADED=0)
target_compile_options(daidalos_model PRIVATE ${DAI_FLAGS})
find_package(Threads REQUIRED)
target_link_libraries(daidalos_model PUBLIC Threads::Threads)

# ---- renderer, assets, editor, examples (need Vulkan headers) -------------------
find_package(Vulkan QUIET)
find_package(X11 QUIET)
if(DAI_WITH_VULKAN AND Vulkan_FOUND)
  message(STATUS "Renderer: Vulkan (X11: ${X11_FOUND})")
  add_custom_command(
    OUTPUT ${CMAKE_BINARY_DIR}/dai_shaders_embed.cpp
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/embed_shaders.py
            ${CMAKE_SOURCE_DIR}/shaders ${CMAKE_BINARY_DIR}/dai_shaders_embed.cpp
    DEPENDS tools/embed_shaders.py
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
    COMMENT "embedding shaders")
  dai_sources(DAI_VK_SOURCES render model_view particles font ui)
  # Clay's header needs C++20
  set_source_files_properties(src/uikit/layout_clay.cpp PROPERTIES COMPILE_OPTIONS -std=c++20)
  # Native (C++) behaviours carry their header as text.
  add_custom_command(
    OUTPUT ${CMAKE_BINARY_DIR}/dai_native_header.cpp
    COMMAND ${Python3_EXECUTABLE} tools/embed_native.py include/dai_native.h ${CMAKE_BINARY_DIR}/dai_native_header.cpp
    DEPENDS include/dai_native.h tools/embed_native.py
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
  list(APPEND DAI_VK_SOURCES ${CMAKE_BINARY_DIR}/dai_shaders_embed.cpp ${CMAKE_BINARY_DIR}/dai_native_header.cpp)
  # Every window system found goes into one library; the window picks at run time.
  find_library(WAYLAND_CLIENT_LIB wayland-client)
  find_library(XKBCOMMON_LIB xkbcommon)
  set(WINDOW_GROUPS "")
  set(WINDOW_DEFS "")
  if(X11_FOUND)
    list(APPEND WINDOW_GROUPS window_x11)
    list(APPEND WINDOW_DEFS DAI_HAS_X11)
  endif()
  if(WAYLAND_CLIENT_LIB AND XKBCOMMON_LIB)
    enable_language(C)
    list(APPEND WINDOW_GROUPS window_wayland)
    list(APPEND WINDOW_DEFS DAI_HAS_WAYLAND)
    list(APPEND DAI_VK_SOURCES src/generated/xdg-shell-protocol.c)
  endif()
  if(WINDOW_GROUPS)
    dai_sources(WINDOW_SOURCES ${WINDOW_GROUPS} window_linux)
    list(APPEND DAI_VK_SOURCES ${WINDOW_SOURCES})
  endif()
  add_library(daidalos_vk STATIC ${DAI_VK_SOURCES})
  target_include_directories(daidalos_vk PUBLIC include PRIVATE src)
  target_compile_options(daidalos_vk PRIVATE ${DAI_FLAGS})
  target_link_libraries(daidalos_vk PUBLIC daidalos daidalos_model Vulkan::Vulkan)
  target_compile_definitions(daidalos_vk PRIVATE ${WINDOW_DEFS})
  if(X11_FOUND)
    target_link_libraries(daidalos_vk PUBLIC X11::X11)
  endif()
  if(WAYLAND_CLIENT_LIB AND XKBCOMMON_LIB)
    target_link_libraries(daidalos_vk PUBLIC ${WAYLAND_CLIENT_LIB} ${XKBCOMMON_LIB})
  endif()

  dai_sources(EDITOR_UI_SOURCES editor_ui)
  target_sources(daidalos_editor PRIVATE ${EDITOR_UI_SOURCES})
  target_link_libraries(daidalos_editor PUBLIC daidalos_vk)

  if(EXISTS "${MNEMOSYNE_DIR}/include/mnemosyne.h")
    message(STATUS "Assets: Mnemosyne at ${MNEMOSYNE_DIR}")
    dai_sources(ASSETS_SOURCES assets)
    add_library(daidalos_assets STATIC ${ASSETS_SOURCES}
      "${MNEMOSYNE_DIR}/src/mne_path.cpp" "${MNEMOSYNE_DIR}/src/mne_vfs.cpp"
      "${MNEMOSYNE_DIR}/src/mne_pack.cpp" "${MNEMOSYNE_DIR}/src/mne_registry.cpp")
    target_include_directories(daidalos_assets PUBLIC include "${MNEMOSYNE_DIR}/include" PRIVATE src "${MNEMOSYNE_DIR}/src")
    set_source_files_properties(${ASSETS_SOURCES} PROPERTIES COMPILE_OPTIONS "${DAI_FLAGS}")
    target_link_libraries(daidalos_assets PUBLIC daidalos_vk)
  endif()

  foreach(ex sandbox_demo vehicle_demo model_viewer particles_demo)
    if(EXISTS "${CMAKE_SOURCE_DIR}/examples/${ex}.cpp")
      add_executable(${ex} examples/${ex}.cpp)
      target_compile_options(${ex} PRIVATE ${DAI_FLAGS})
      target_link_libraries(${ex} PRIVATE daidalos_vk)
    endif()
  endforeach()
  if(X11_FOUND)
    add_executable(window_demo examples/window_demo.cpp)
    target_link_libraries(window_demo PRIVATE daidalos_vk)
    target_compile_options(window_demo PRIVATE ${DAI_FLAGS})
  endif()
  # ---- game session, shipped runtime and agent tool (no editor code) ----------
  if(EXISTS "${CMAKE_SOURCE_DIR}/extern/quickjs/libquickjs.a")
    dai_sources(DAI_GAME_SOURCES game script)
    dai_sources(DAI_SCRIPT_SOURCES script)
    set_source_files_properties(${DAI_SCRIPT_SOURCES} PROPERTIES COMPILE_OPTIONS -ffp-contract=off)
    add_library(daidalos_game STATIC ${DAI_GAME_SOURCES})
    target_include_directories(daidalos_game PUBLIC include src/game src/film PRIVATE src extern/quickjs)
    target_compile_definitions(daidalos_game PUBLIC DAI_WITH_SCRIPT)
    target_compile_options(daidalos_game PRIVATE ${DAI_FLAGS})
    target_link_libraries(daidalos_game PUBLIC daidalos_vk
      "${CMAKE_SOURCE_DIR}/extern/quickjs/libquickjs.a" ${CMAKE_DL_LIBS})
    add_executable(daidalos_runtime examples/runtime_main.cpp)
    target_compile_options(daidalos_runtime PRIVATE ${DAI_FLAGS})
    target_link_libraries(daidalos_runtime PRIVATE daidalos_game)
    dai_sources(DAI_AGENT_SOURCES agent cad)
    add_executable(dai ${DAI_AGENT_SOURCES})
    target_include_directories(dai PRIVATE src src/agent)
    if(HAVE_AULOS)
      target_include_directories(dai PRIVATE "${AULOS_DIR}/include")
    else()
      target_compile_definitions(dai PRIVATE DAI_NO_AUDIO)
    endif()
    target_compile_options(dai PRIVATE ${DAI_FLAGS})
    target_link_libraries(dai PRIVATE daidalos_game)
  endif()

  add_executable(daifracture tools/daifracture.cpp src/dai_fracture.cpp src/dai_gltf_geom.cpp src/dai_gltf_write.cpp src/dai_json.cpp)
  target_include_directories(daifracture PRIVATE include src)
  target_compile_options(daifracture PRIVATE ${DAI_FLAGS})
else()
  message(STATUS "Renderer: skipped (Vulkan headers missing, or DAI_WITH_VULKAN=OFF)")
endif()
