cmake_minimum_required(VERSION 3.20)
project(openbg LANGUAGES C CXX)
option(OPENBG_PLAYERS_ONLY "Skip editor and editor dependencies" OFF)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE)
	set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-Wall> $<$<COMPILE_LANGUAGE:CXX>:-Wextra> $<$<COMPILE_LANGUAGE:CXX>:-Wpedantic>)

# Windows 10 and 11 build with MinGW-w64 (GCC or Clang; MSYS2's UCRT64 environment, or a cross
# compiler). The C++ runtime is linked in, so the programs need no compiler DLLs, and an embedded
# manifest makes UTF-8 the process code page, so narrow-string file APIs take any path.
if(WIN32)
	add_compile_definitions(_USE_MATH_DEFINES NOMINMAX WIN32_LEAN_AND_MEAN _WIN32_WINNT=0x0A00)
	if(MINGW)
		add_link_options(-static -static-libgcc -static-libstdc++)
	endif()
	enable_language(RC)
	set(OPENBG_WINDOWS_RESOURCES ${CMAKE_CURRENT_SOURCE_DIR}/app/windows/openbg.rc)
endif()

# GothicKit dmusic (third_party/dmusic, MIT): DirectMusic style segments and DLS synthesis for the
# songs. Built here as a static library; macOS has no C11 <threads.h>, so it uses its POSIX shim
# (Windows its Win32 one).
file(GLOB DMUSIC_SOURCES third_party/dmusic/src/*.c third_party/dmusic/src/io/*.c)
if(WIN32)
	set(DMUSIC_THREAD third_party/dmusic/src/thread/Thread.Win32.c)
else()
	set(DMUSIC_THREAD third_party/dmusic/src/thread/Thread.Posix.c)
endif()
add_library(dmusic STATIC ${DMUSIC_SOURCES} ${DMUSIC_THREAD})
set_target_properties(dmusic PROPERTIES C_STANDARD 11)
target_include_directories(dmusic PUBLIC third_party/dmusic/include PRIVATE third_party/dmusic/src)
target_compile_definitions(dmusic PUBLIC DM_STATIC=1 PRIVATE DM_BUILD=1)
target_compile_options(dmusic PRIVATE -w)
if(UNIX AND NOT APPLE)
	# The C test executable does not get libm from the C++ linker driver.
	target_link_libraries(dmusic PRIVATE m)
endif()
if(MINGW)
	# MinGW declares gmtime_r (used by dmusic's logger) only for POSIX thread-safe functions.
	target_compile_definitions(dmusic PRIVATE _POSIX_THREAD_SAFE_FUNCTIONS=200112L)
endif()
# dmusic tables that are DirectX's own data (dmsynth.dll's filter coefficients, dmime.dll's curve
# shapes) are read from the game disc at build time; without the disc they fall back.
set(OPENBG_GAME_ISO "${CMAKE_CURRENT_SOURCE_DIR}/../source/Battlegrounds.iso" CACHE FILEPATH "the game disc image")
find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(DIRECTX_TABLES ${CMAKE_CURRENT_BINARY_DIR}/generated/_MsFilterTables.h ${CMAKE_CURRENT_BINARY_DIR}/generated/_MsCurveTables.h)
add_custom_command(OUTPUT ${DIRECTX_TABLES}
	COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/../re/scripts/directx_tables.py ${CMAKE_CURRENT_BINARY_DIR}/generated --iso ${OPENBG_GAME_ISO}
	DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/../re/scripts/directx_tables.py
	COMMENT "Reading DirectX's tables from the game disc")
target_sources(dmusic PRIVATE ${DIRECTX_TABLES})
target_include_directories(dmusic PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/generated)

# openindeo (github.com/kadima-tech/openindeo, MIT): Indeo 4/5 video, the Image\AVI textures
# Cinepak does not cover. A checkout next to this repository is used when there is one
# (OPENINDEO_DIR); otherwise it is fetched.
set(OPENINDEO_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../openindeo" CACHE PATH "openindeo source")
set(OPENINDEO_TOOLS OFF CACHE BOOL "" FORCE)
if(EXISTS "${OPENINDEO_DIR}/CMakeLists.txt")
	add_subdirectory(${OPENINDEO_DIR} openindeo)
else()
	include(FetchContent)
	set(OPENINDEO_GIT_TAG "main" CACHE STRING "openindeo revision")
	FetchContent_Declare(openindeo GIT_REPOSITORY https://github.com/kadima-tech/openindeo.git GIT_TAG ${OPENINDEO_GIT_TAG})
	FetchContent_MakeAvailable(openindeo)
endif()

# Core data layer: DE_CContents stream, block decompression, .DEObjects container.
add_library(de STATIC
	src/de/contents.cpp
	src/de/lzrw3a.cpp
	src/de/md5.cpp
	src/de/objects_file.cpp
	src/de/objects_model.cpp
	src/de/pcode.cpp
	src/de/image.cpp
	src/de/avi.cpp
	src/de/mesh.cpp
	src/de/font.cpp
	src/de/sound.cpp
	src/de/value.cpp
	src/de/particles.cpp
	src/de/texture.cpp
	src/de/scene.cpp
	src/de/anim.cpp
	src/de/lighting.cpp
	src/de/platform.cpp
	src/de/mods.cpp
)
target_include_directories(de PUBLIC src)
target_link_libraries(de PRIVATE openindeo)
if(WIN32)
	target_link_libraries(de PRIVATE shell32 ole32 uuid)
endif()

# Script VM: compiled VMCode (VMC2) reader, bytecode decoder.
add_library(vm STATIC
	src/vm/vmcode.cpp
	src/vm/disasm.cpp
	src/vm/memory.cpp
	src/vm/script.cpp
	src/vm/executor.cpp
	src/vm/pcode_parser.cpp
	src/vm/compiler.cpp
)
target_link_libraries(vm PUBLIC de)

# ENet (github.com/lsalzman/enet, MIT): the network transport's UDP socket, reliable ordered and
# unreliable channels. Pinned to 1.3.18; -DFETCHCONTENT_SOURCE_DIR_ENET=<dir> uses a local checkout.
include(FetchContent)
FetchContent_Declare(enet
	URL https://codeload.github.com/lsalzman/enet/tar.gz/2662c0de09e36f2a2030ccc2c528a3e4c9e8138a
	URL_HASH SHA256=37381831c5ccbb41c3c71e867203fee847670f67717f297f930290d18985ad5f
	DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(enet)
target_include_directories(enet PUBLIC ${enet_SOURCE_DIR}/include)
target_compile_options(enet PRIVATE -w)

# Monocypher (monocypher.org, BSD-2-Clause or CC0): the game traffic's X25519 key exchange, Ed25519
# host identities and XChaCha20-Poly1305 (src/net/secure.h). Pinned to 4.0.3.
FetchContent_Declare(monocypher
	URL https://codeload.github.com/LoupVaillant/Monocypher/tar.gz/ab2b16dd619ad5f6979a4fbe69cfa324a6fcc35f
	URL_HASH SHA256=60dda1114a817826a0c753275190968e1b4a2d9f7e31e3d6daa09272c4746f5f
	DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(monocypher)
add_library(monocypher STATIC ${monocypher_SOURCE_DIR}/src/monocypher.c ${monocypher_SOURCE_DIR}/src/optional/monocypher-ed25519.c)
target_include_directories(monocypher PUBLIC ${monocypher_SOURCE_DIR}/src ${monocypher_SOURCE_DIR}/src/optional)

# The byte link between the machines of a network session (src/net/link.h), its ENet transport and
# the lobby protocol (src/net/lobby.h, server/ in this repository).
add_library(net STATIC src/net/link.cpp src/net/enet_link.cpp src/net/secure.cpp src/net/lobby.cpp)
target_include_directories(net PUBLIC src)
target_link_libraries(net PRIVATE enet PUBLIC monocypher)
if(WIN32)
	target_link_libraries(net PRIVATE bcrypt)
endif()

# Game runtime: native objects and intrinsics for compiled scripts.
add_library(game STATIC
	src/game/runtime.cpp
	src/game/natives_core.cpp
	src/game/natives_ai.cpp
	src/game/natives_combat.cpp
	src/game/natives_script.cpp
	src/game/natives_transform.cpp
	src/game/particles.cpp
	src/game/forces.cpp
	src/game/grapple.cpp
	src/game/creatures.cpp
	src/game/needs.cpp
	src/game/music.cpp
	src/game/simple_physics.cpp
	src/game/observer.cpp
	src/game/impulses.cpp
	src/game/navigation.cpp
	src/game/session.cpp
	src/game/replay.cpp
	src/game/ui.cpp
	src/game/controls.cpp
	src/game/descriptions.cpp
	src/game/netplay.cpp
	src/game/netgame.cpp
)
target_link_libraries(game PUBLIC vm de net)
# The engine version the network handshake compares (the launcher's release version when it builds).
if(DEFINED OPENBG_VERSION)
	set(OPENBG_ENGINE_VERSION "${OPENBG_VERSION}")
else()
	set(OPENBG_ENGINE_VERSION "dev")
endif()
set_source_files_properties(src/game/netgame.cpp PROPERTIES COMPILE_DEFINITIONS "OPENBG_ENGINE_VERSION=\"${OPENBG_ENGINE_VERSION}\"")

add_executable(deobj-dump tools/deobj_dump.cpp)
find_package(ZLIB REQUIRED)
target_link_libraries(deobj-dump PRIVATE vm ZLIB::ZLIB)

enable_testing()
add_executable(music-clock-tests tests/music_clock.c)
target_include_directories(music-clock-tests PRIVATE third_party/dmusic/src)
target_link_libraries(music-clock-tests PRIVATE dmusic)
add_test(NAME music-clock COMMAND music-clock-tests)
add_executable(de-tests tests/de_tests.cpp)
target_link_libraries(de-tests PRIVATE vm)
# The transport on localhost, no game data needed.
add_executable(net-tests tests/net_tests.cpp)
target_link_libraries(net-tests PRIVATE net enet)
add_test(NAME net-tests COMMAND net-tests)
# Pure computations behind natives (src/game/native_math.h), no game data needed.
add_executable(game-unit-tests tests/game_unit_tests.cpp)
target_include_directories(game-unit-tests PRIVATE src)
add_test(NAME game-unit-tests COMMAND game-unit-tests)
# World behaviour on objects the test makes (an empty data folder).
add_executable(game-world-tests tests/game_world_tests.cpp)
target_link_libraries(game-world-tests PRIVATE game)
add_test(NAME game-world-tests COMMAND game-world-tests)
# The player's mod list (src/de/mods.h) as the launchers write it, no game data needed.
add_executable(mods-tests tests/mods_tests.cpp)
target_link_libraries(mods-tests PRIVATE de)
add_test(NAME mods-tests COMMAND mods-tests)
# The computer fighters' item rule (game/needs.h), on fighters the test makes.
add_executable(game-needs-tests tests/game_needs_tests.cpp)
target_link_libraries(game-needs-tests PRIVATE game)
add_test(NAME game-needs-tests COMMAND game-needs-tests)
# The port follows the last official patch, 2.123 (PATCHES.md); the disc's 2.090 data still loads.
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../source/patched/v2123/Data")
	set(OPENBG_DEFAULT_DATA "${CMAKE_CURRENT_SOURCE_DIR}/../source/patched/v2123/Data")
else()
	set(OPENBG_DEFAULT_DATA "${CMAKE_CURRENT_SOURCE_DIR}/../source/extracted/App_Executables/Data")
endif()
set(OPENBG_DATA_DIR "${OPENBG_DEFAULT_DATA}" CACHE PATH "Original game Data directory")
add_executable(game-charger-tests tests/game_charger_tests.cpp)
target_link_libraries(game-charger-tests PRIVATE game)
add_test(NAME game-charger-tests COMMAND game-charger-tests "${OPENBG_DATA_DIR}")
add_test(NAME de-tests COMMAND de-tests "${OPENBG_DATA_DIR}")
# Walks all 728 MB of shipped data (~20 s); exclude with: ctest -LE full
add_test(NAME de-all-files COMMAND de-tests "${OPENBG_DATA_DIR}" --all)
set_tests_properties(de-all-files PROPERTIES LABELS full)
add_executable(vmc2-tests tests/vmc2_tests.cpp)
target_link_libraries(vmc2-tests PRIVATE vm)
add_test(NAME vmc2-writer COMMAND vmc2-tests "${OPENBG_DATA_DIR}")
if(NOT OPENBG_PLAYERS_ONLY)
# tools/deobjects-editor's JSON form, written and read back by the engine's reader.
set(DEOBJECTS_EDITOR ${CMAKE_CURRENT_SOURCE_DIR}/../tools/deobjects-editor/src)
add_library(deobjects-convert STATIC ${DEOBJECTS_EDITOR}/json.cpp ${DEOBJECTS_EDITOR}/schema.cpp
	${DEOBJECTS_EDITOR}/convert.cpp)
target_include_directories(deobjects-convert PUBLIC ${DEOBJECTS_EDITOR})
target_link_libraries(deobjects-convert PUBLIC de)
add_executable(deobjects-data-tests tests/deobjects_tests.cpp)
target_link_libraries(deobjects-data-tests PRIVATE game deobjects-convert)
add_test(NAME deobjects-edit-reload COMMAND deobjects-data-tests "${OPENBG_DATA_DIR}")
# Unpacks and packs every file of the Data folder (~10 s); each must come back byte for byte.
add_test(NAME deobjects-round-trip COMMAND deobjects-data-tests "${OPENBG_DATA_DIR}" --all)
set_tests_properties(deobjects-round-trip PROPERTIES LABELS full)

# glTF 2.0 for the editor's model import and export: cgltf (MIT) pinned to v1.15, and stb_image
# (MIT / public domain) for JPEG textures, pinned to a commit (stb has no release tags).
FetchContent_Declare(cgltf
	URL https://github.com/jkuhlmann/cgltf/archive/refs/tags/v1.15.tar.gz
	URL_HASH SHA256=84e352092e5cd6aab7f66de62ddb66beb5e6f18d412ca9d12950d7a55bfef25a
	SOURCE_SUBDIR headers-only
	DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_Declare(stb
	URL https://codeload.github.com/nothings/stb/tar.gz/21866938dc8288aec83f31bb02e655a0d3847cd7
	URL_HASH SHA256=53acae7521c3456309e5ca44a738819040e2c458b1a8e808d2950abbea5e146c
	SOURCE_SUBDIR headers-only
	DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(cgltf stb)

# The content editor's data model (docs/EDITOR_SPEC.md): add-on projects, pilots, validation.
add_library(editor-core STATIC editor/core/addon.cpp editor/core/content.cpp editor/core/pilot.cpp editor/core/image_io.cpp
	editor/core/validate.cpp editor/core/arena.cpp editor/core/script.cpp editor/core/tournament.cpp editor/core/har.cpp editor/core/help.cpp
	editor/core/gltf.cpp editor/core/gltf_libs.c editor/core/model_export.cpp editor/core/model_import.cpp editor/core/har_import.cpp
	editor/core/mesh_simplify.cpp)
target_include_directories(editor-core PUBLIC editor/core)
target_include_directories(editor-core PRIVATE ${cgltf_SOURCE_DIR} ${stb_SOURCE_DIR})
set_source_files_properties(editor/core/gltf_libs.c PROPERTIES COMPILE_OPTIONS -w)
find_package(Threads REQUIRED)
target_link_libraries(editor-core PUBLIC game de vm deobjects-convert ZLIB::ZLIB Threads::Threads)
add_executable(editor-tests tests/editor_tests.cpp)
target_link_libraries(editor-tests PRIVATE editor-core game)
add_test(NAME editor-pilot COMMAND editor-tests "${OPENBG_DATA_DIR}")
add_executable(editor-arena-tests tests/editor_arena_tests.cpp)
target_link_libraries(editor-arena-tests PRIVATE editor-core game)
add_test(NAME editor-arena COMMAND editor-arena-tests "${OPENBG_DATA_DIR}")
add_executable(editor-assets-tests tests/editor_assets_tests.cpp)
target_link_libraries(editor-assets-tests PRIVATE editor-core game)
add_test(NAME editor-tournament COMMAND editor-assets-tests "${OPENBG_DATA_DIR}" tournament)
add_test(NAME editor-har COMMAND editor-assets-tests "${OPENBG_DATA_DIR}" har)
add_test(NAME editor-help COMMAND editor-assets-tests "${OPENBG_DATA_DIR}" help)
add_executable(editor-gltf-tests tests/editor_gltf_tests.cpp)
target_link_libraries(editor-gltf-tests PRIVATE editor-core game)
add_test(NAME editor-gltf COMMAND editor-gltf-tests)
add_test(NAME editor-gltf-import COMMAND editor-gltf-tests "${OPENBG_DATA_DIR}")
add_executable(editor-har-import-tests tests/editor_har_import_tests.cpp)
target_link_libraries(editor-har-import-tests PRIVATE editor-core game)
add_test(NAME editor-har-import COMMAND editor-har-import-tests "${OPENBG_DATA_DIR}")

endif() # NOT OPENBG_PLAYERS_ONLY
# Native viewer (SDL2 + OpenGL 4.1 core).
if(NOT TARGET SDL2::SDL2)
	find_package(SDL2 REQUIRED)
endif()
# On Linux, link libGL.so.1: every OpenGL driver stack provides it, while GLVND's
# libOpenGL.so.0 is a separate package some distributions do not install.
set(OpenGL_GL_PREFERENCE LEGACY)
find_package(OpenGL REQUIRED)
# SDL's main() wrapper turns the Windows command line into UTF-8 arguments.
set(OPENBG_SDL_LIBS SDL2::SDL2)
if(WIN32 AND TARGET SDL2::SDL2main)
	set(OPENBG_SDL_LIBS SDL2::SDL2main SDL2::SDL2)
endif()
add_executable(openbg-viewer app/viewer.cpp app/fighter_model.cpp)
target_link_libraries(openbg-viewer PRIVATE de ${OPENBG_SDL_LIBS} OpenGL::GL ZLIB::ZLIB)
add_executable(openbg-arena app/arena.cpp app/render.cpp app/glow.cpp)
target_link_libraries(openbg-arena PRIVATE de ${OPENBG_SDL_LIBS} OpenGL::GL ZLIB::ZLIB)
add_executable(pcc tools/pcc.cpp)
target_link_libraries(pcc PRIVATE vm)
add_executable(openbg-brain tools/brain.cpp)
target_link_libraries(openbg-brain PRIVATE vm)
# A registry with everything unlocked, for playtesters (tools/unlock_all.cpp).
add_executable(openbg-unlock-all tools/unlock_all.cpp)
target_link_libraries(openbg-unlock-all PRIVATE game)
add_executable(openbg-fight app/fight.cpp app/game_view.cpp app/scene_lights.cpp
	app/shadows.cpp app/render.cpp app/overlay.cpp app/particles_gl.cpp app/audio.cpp app/music_player.cpp app/glow.cpp)
target_link_libraries(openbg-fight PRIVATE game dmusic ${OPENBG_SDL_LIBS} OpenGL::GL ZLIB::ZLIB)
add_executable(openbg-net app/net_harness.cpp app/game_view.cpp app/scene_lights.cpp
	app/shadows.cpp app/render.cpp app/overlay.cpp app/particles_gl.cpp app/audio.cpp app/music_player.cpp app/glow.cpp)
target_link_libraries(openbg-net PRIVATE game dmusic ${OPENBG_SDL_LIBS} OpenGL::GL ZLIB::ZLIB)
add_executable(openbg app/frontend.cpp app/game_view.cpp app/scene_lights.cpp
	app/shadows.cpp app/render.cpp app/overlay.cpp app/particles_gl.cpp app/audio.cpp app/music_player.cpp app/glow.cpp)
target_link_libraries(openbg PRIVATE game dmusic ${OPENBG_SDL_LIBS} OpenGL::GL ZLIB::ZLIB)
if(NOT OPENBG_PLAYERS_ONLY)
# The content editor (openbg-editor): Dear ImGui's docking branch (MIT, v1.93.1) on SDL2 + OpenGL 4.1, with
# Inter, JetBrains Mono (SIL OFL 1.1) and Lucide icons (ISC) from third_party/fonts built in.
include(FetchContent)
FetchContent_Declare(imgui
	URL https://github.com/ocornut/imgui/archive/refs/tags/v1.93.1-docking.tar.gz
	URL_HASH SHA256=055a0b9023905e7ad9c0852706a7b19ca4cc8a34e56f4b25732edb9d8efda961
	DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(imgui)
add_library(imgui STATIC ${imgui_SOURCE_DIR}/imgui.cpp ${imgui_SOURCE_DIR}/imgui_draw.cpp ${imgui_SOURCE_DIR}/imgui_tables.cpp
	${imgui_SOURCE_DIR}/imgui_widgets.cpp ${imgui_SOURCE_DIR}/backends/imgui_impl_sdl2.cpp
	${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp ${imgui_SOURCE_DIR}/misc/cpp/imgui_stdlib.cpp)
target_include_directories(imgui PUBLIC ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends ${imgui_SOURCE_DIR}/misc/cpp)
target_link_libraries(imgui PUBLIC SDL2::SDL2 ${CMAKE_DL_LIBS})
target_compile_options(imgui PRIVATE -w)
target_compile_definitions(imgui PUBLIC IMGUI_DEFINE_MATH_OPERATORS)
if(WIN32)
	target_link_libraries(imgui PUBLIC imm32)
endif()
set(EDITOR_FONTS ${CMAKE_CURRENT_SOURCE_DIR}/third_party/fonts)
set(EDITOR_FONT_FILES
	font_inter_regular=${EDITOR_FONTS}/Inter-Regular.ttf
	font_inter_semibold=${EDITOR_FONTS}/Inter-SemiBold.ttf
	font_jetbrains_mono=${EDITOR_FONTS}/JetBrainsMono-Regular.ttf
	font_lucide=${EDITOR_FONTS}/lucide.ttf)
string(REPLACE ";" "|" EDITOR_FONT_LIST "${EDITOR_FONT_FILES}")
add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/generated/editor_fonts.cpp
	COMMAND ${CMAKE_COMMAND} -DOUT=${CMAKE_CURRENT_BINARY_DIR}/generated/editor_fonts.cpp "-DFILES=${EDITOR_FONT_LIST}"
		-P ${CMAKE_CURRENT_SOURCE_DIR}/editor/embed.cmake
	DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/editor/embed.cmake ${EDITOR_FONTS}/Inter-Regular.ttf ${EDITOR_FONTS}/Inter-SemiBold.ttf
		${EDITOR_FONTS}/JetBrainsMono-Regular.ttf ${EDITOR_FONTS}/lucide.ttf
	COMMENT "Embedding the editor's fonts" VERBATIM)
add_executable(openbg-editor editor/app/main.cpp editor/app/editor.cpp editor/app/browser.cpp editor/app/object_view.cpp editor/app/pilot_doc.cpp editor/app/widgets.cpp
	editor/app/theme.cpp editor/app/preview.cpp editor/app/launch.cpp editor/app/file_dialog.cpp app/fighter_model.cpp
	${CMAKE_CURRENT_BINARY_DIR}/generated/editor_fonts.cpp
	editor/app/assets.cpp editor/app/code_view.cpp editor/app/tournament_doc.cpp editor/app/har_doc.cpp editor/app/models.cpp
	editor/app/robot_import.cpp)
# The world side: arena viewports and play in editor, on the game's own renderer and runtime.
target_sources(openbg-editor PRIVATE editor/app/world_view.cpp editor/app/world_panels.cpp editor/app/pie.cpp
	app/game_view.cpp app/scene_lights.cpp app/shadows.cpp app/render.cpp app/overlay.cpp app/particles_gl.cpp app/audio.cpp
	app/music_player.cpp app/glow.cpp)
target_include_directories(openbg-editor PRIVATE app)
target_link_libraries(openbg-editor PRIVATE editor-core game dmusic imgui ${OPENBG_SDL_LIBS} OpenGL::GL ZLIB::ZLIB)
if(WIN32)
	set_target_properties(openbg-editor PROPERTIES WIN32_EXECUTABLE TRUE)
endif()
endif() # NOT OPENBG_PLAYERS_ONLY

if(WIN32)
	# Every program gets the manifest: UTF-8 arguments and paths, DPI awareness, Windows 10/11.
	foreach(program deobj-dump de-tests net-tests mods-tests vmc2-tests deobjects-data-tests editor-tests editor-arena-tests editor-assets-tests editor-gltf-tests editor-har-import-tests openbg-viewer openbg-arena pcc openbg-brain openbg-fight openbg-net openbg openbg-editor)
		if(TARGET ${program})
			target_sources(${program} PRIVATE ${OPENBG_WINDOWS_RESOURCES})
		endif()
	endforeach()
endif()
