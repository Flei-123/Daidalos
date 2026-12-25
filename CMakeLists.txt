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

add_library(daidalos STATIC
  src/dai_engine.cpp src/dai_constraints.cpp src/dai_surface.cpp src/physics_null.cpp src/dai_audio.cpp
  src/dai_scene.cpp src/dai_scene_instances.cpp src/dai_input.cpp src/dai_project.cpp src/dai_material.cpp src/dai_effects.cpp
  src/dai_environment.cpp
  src/nav/nav_solid.cpp src/nav/nav_grid.cpp src/nav/nav_search.cpp src/nav/nav_world.cpp src/nav/nav_paint.cpp
  src/dai_doc.cpp src/dai_doc_text.cpp src/dai_doc_sync.cpp src/dai_doc_sync_follow.cpp
  src/dai_doc_sync_vehicle.cpp)
target_include_directories(daidalos PUBLIC include PRIVATE src)
target_compile_options(daidalos PRIVATE ${DAI_FLAGS})
target_link_libraries(daidalos PUBLIC Threads::Threads m)

# dai_engine.cpp is compiled WITHOUT the Talos include path on purpose (leak
# test, see build.sh). Only the backend file sees talos.h.
if(HAVE_TALOS)
  add_library(daidalos_talos OBJECT src/physics_talos.cpp src/physics_talos_vehicle.cpp)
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
add_library(daidalos_editor STATIC
  src/dai_editor.cpp src/dai_dock.cpp
  src/dai_show.cpp src/dai_show_sample.cpp src/dai_show_assign.cpp src/dai_show_plan.cpp
  src/dai_show_check.cpp src/dai_show_export.cpp src/dai_zip.cpp)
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
dai_test(test_editor   tests/test_editor.cpp)
dai_test(test_editor_live tests/test_editor_live.cpp)
dai_test(test_doc      tests/test_doc.cpp)
dai_test(test_play     tests/test_play.cpp)
dai_test(test_cam      tests/test_cam.cpp)
dai_test(test_image    tests/test_image.cpp src/dai_inflate.cpp src/dai_jpeg.cpp)
dai_test(test_deflate  tests/test_deflate.cpp src/dai_image.cpp src/dai_deflate.cpp src/dai_inflate.cpp src/dai_jpeg.cpp)
set(DAI_FONT_SOURCES src/dai_font.cpp src/font/cff.cpp src/font/cmap.cpp src/font/glyf.cpp src/font/kerning.cpp
    src/font/raster.cpp)
dai_test(test_font     tests/test_font.cpp ${DAI_FONT_SOURCES})
dai_test(test_svg      tests/test_svg.cpp src/dai_svg.cpp src/dai_icons.cpp)
dai_test(test_project  tests/test_project.cpp)
dai_test(test_land     tests/test_land.cpp src/land/heightmap.cpp src/land/scatter_rules.cpp src/land/sky_stops.cpp src/game/glow_plate.cpp)
dai_test(test_film     tests/test_film.cpp src/film/words.cpp src/film/time_value.cpp src/film/parse.cpp
                       src/film/parse_tracks.cpp src/film/parse_media.cpp src/film/parse_video.cpp src/film/curve.cpp
                       src/film/pixels.cpp src/film/video_time.cpp src/film/display_size.cpp
                       src/film/title/parse_title.cpp)
target_include_directories(test_film PRIVATE src/film)
dai_test(test_titles   tests/test_titles.cpp src/film/words.cpp src/film/time_value.cpp src/film/parse.cpp
                       src/film/parse_tracks.cpp src/film/parse_media.cpp src/film/parse_video.cpp src/film/curve.cpp
                       src/film/pixels.cpp src/film/check_titles.cpp src/film/title/parse_title.cpp
                       src/film/title/font_cache.cpp src/film/title/layout.cpp src/film/title/motion.cpp
                       src/film/title/mask.cpp src/film/title/paint.cpp ${DAI_FONT_SOURCES})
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
file(GLOB GPUTEX_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/gputex/*.cpp)
add_library(daidalos_gputex OBJECT ${GPUTEX_SOURCES})
target_include_directories(daidalos_gputex PRIVATE include src)
target_compile_options(daidalos_gputex PRIVATE ${DAI_FLAGS})
file(GLOB DAITEX_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/daitex/*.cpp)
add_library(daidalos_daitex OBJECT ${DAITEX_SOURCES})
target_include_directories(daidalos_daitex PRIVATE include src)
# No fused multiply-add: a graph bakes to the same bits on every machine.
target_compile_options(daidalos_daitex PRIVATE ${DAI_FLAGS} -ffp-contract=off)

# ---- modelling core: recipe -> mesh -> textures -> glTF, no renderer -------------
file(GLOB ASSETLIB_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/assetlib/*.cpp)
file(GLOB LIGHT_SOURCES CONFIGURE_DEPENDS src/light/*.cpp src/light/bake/*.cpp)
set_source_files_properties(${LIGHT_SOURCES} PROPERTIES COMPILE_OPTIONS -ffp-contract=off)
add_library(daidalos_model STATIC
  src/modelling/api.cpp src/modelling/assemble.cpp src/modelling/bake.cpp src/modelling/bvh.cpp
  src/modelling/check.cpp src/modelling/clips.cpp src/modelling/cloth.cpp src/modelling/displace.cpp src/modelling/export.cpp
  src/modelling/flow.cpp src/modelling/hull.cpp src/modelling/mask.cpp src/modelling/material.cpp
  src/modelling/mesh.cpp src/modelling/noise.cpp src/modelling/part.cpp src/modelling/path.cpp
  src/modelling/polygonise.cpp src/modelling/recipe.cpp src/modelling/report.cpp src/modelling/sdf.cpp
  src/modelling/shape_blockout.cpp src/modelling/shape_cloth.cpp src/modelling/shape_field.cpp src/modelling/shape_membrane.cpp
  src/modelling/shape_scatter.cpp src/modelling/shape_sweep.cpp src/modelling/shapes.cpp
  src/modelling/simplify.cpp src/modelling/skeleton.cpp src/modelling/skin.cpp src/modelling/texture.cpp src/modelling/thin_out.cpp src/modelling/unwrap.cpp
  ${ASSETLIB_SOURCES} src/dai_http.cpp src/dai_zip.cpp src/dai_hdr.cpp src/dai_material.cpp src/dai_json_write.cpp
  src/dai_gltf_write.cpp src/dai_gltf_geom.cpp src/dai_json.cpp src/dai_image.cpp src/dai_deflate.cpp src/dai_inflate.cpp
  src/dai_jpeg.cpp ${LIGHT_SOURCES}
  thirdparty/meshoptimizer/allocator.cpp thirdparty/meshoptimizer/simplifier.cpp
  thirdparty/xatlas/xatlas.cpp $<TARGET_OBJECTS:daidalos_daitex> $<TARGET_OBJECTS:daidalos_gputex>)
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
find_package(Python3 COMPONENTS Interpreter QUIET)
if(DAI_WITH_VULKAN AND Vulkan_FOUND AND Python3_FOUND)
  message(STATUS "Renderer: Vulkan (X11: ${X11_FOUND})")
  add_custom_command(
    OUTPUT ${CMAKE_BINARY_DIR}/dai_shaders_embed.cpp
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/embed_shaders.py
            ${CMAKE_SOURCE_DIR}/shaders ${CMAKE_BINARY_DIR}/dai_shaders_embed.cpp
    DEPENDS tools/embed_shaders.py
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
    COMMENT "embedding shaders")
  file(GLOB DAI_HUD_SOURCES src/hud/*.cpp)
  # every renderer source except the window backends, of which one is chosen below
  file(GLOB DAI_RHI_SOURCES src/rhi_vulkan*.cpp)
  list(FILTER DAI_RHI_SOURCES EXCLUDE REGEX "rhi_vulkan_window")
  set(DAI_VK_SOURCES
    ${DAI_RHI_SOURCES}
    src/dai_terrain_lod.cpp
    src/dai_glow.cpp
    ${CMAKE_BINARY_DIR}/dai_shaders_embed.cpp
    src/dai_meshgen.cpp
    src/dai_gltf.cpp src/dai_fracture.cpp
    src/dai_particles.cpp ${DAI_FONT_SOURCES} src/dai_svg.cpp src/dai_icons.cpp
    src/dai_ui.cpp src/dai_update.cpp src/dai_http.cpp src/dai_jpeg.cpp src/dai_tr.cpp src/dai_strings.cpp
    src/dai_thumb.cpp ${DAI_HUD_SOURCES})
  if(X11_FOUND)
    list(APPEND DAI_VK_SOURCES src/rhi_vulkan_window.cpp)
  endif()
  add_library(daidalos_vk STATIC ${DAI_VK_SOURCES})
  target_include_directories(daidalos_vk PUBLIC include PRIVATE src)
  target_compile_options(daidalos_vk PRIVATE ${DAI_FLAGS})
  target_link_libraries(daidalos_vk PUBLIC daidalos daidalos_model Vulkan::Vulkan)
  if(X11_FOUND)
    target_link_libraries(daidalos_vk PUBLIC X11::X11)
  endif()

  target_sources(daidalos_editor PRIVATE src/dai_editor_ui.cpp src/dai_show_ui.cpp)
  target_link_libraries(daidalos_editor PUBLIC daidalos_vk)

  if(EXISTS "${MNEMOSYNE_DIR}/include/mnemosyne.h")
    message(STATUS "Assets: Mnemosyne at ${MNEMOSYNE_DIR}")
    add_library(daidalos_assets STATIC src/dai_assets.cpp
      "${MNEMOSYNE_DIR}/src/mne_path.cpp" "${MNEMOSYNE_DIR}/src/mne_vfs.cpp"
      "${MNEMOSYNE_DIR}/src/mne_pack.cpp" "${MNEMOSYNE_DIR}/src/mne_registry.cpp")
    target_include_directories(daidalos_assets PUBLIC include "${MNEMOSYNE_DIR}/include" PRIVATE src "${MNEMOSYNE_DIR}/src")
    set_source_files_properties(src/dai_assets.cpp PROPERTIES COMPILE_OPTIONS "${DAI_FLAGS}")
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
    file(GLOB DAI_GAME_SOURCES src/game/*.cpp src/film/*.cpp src/film/title/*.cpp src/land/*.cpp src/light/*.cpp)
    add_library(daidalos_game STATIC ${DAI_GAME_SOURCES}
      src/dai_hdr.cpp src/dai_vfs.cpp src/dai_export.cpp src/dai_script.cpp src/dai_json_write.cpp)
    target_include_directories(daidalos_game PUBLIC include src/game src/film PRIVATE src extern/quickjs)
    target_compile_definitions(daidalos_game PUBLIC DAI_WITH_SCRIPT)
    target_compile_options(daidalos_game PRIVATE ${DAI_FLAGS})
    target_link_libraries(daidalos_game PUBLIC daidalos_vk
      "${CMAKE_SOURCE_DIR}/extern/quickjs/libquickjs.a" ${CMAKE_DL_LIBS})
    add_executable(daidalos_runtime examples/runtime_main.cpp)
    target_compile_options(daidalos_runtime PRIVATE ${DAI_FLAGS})
    target_link_libraries(daidalos_runtime PRIVATE daidalos_game)
    file(GLOB DAI_AGENT_SOURCES src/agent/*.cpp src/agent/commands/*.cpp)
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
  message(STATUS "Renderer: skipped (Vulkan headers or python3 missing, or DAI_WITH_VULKAN=OFF)")
endif()
