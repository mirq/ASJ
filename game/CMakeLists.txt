cmake_minimum_required(VERSION 3.14)
project(asj)

string(TOLOWER ${PROJECT_NAME} PROJECT_NAME_LOWER)

# A 7 MHz 68000 cannot sustain the vector renderer with an unoptimized build.
if(NOT CMAKE_BUILD_TYPE)
	set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

if(NOT AMIGA)
	message(SEND_ERROR "This project only compiles for Amiga")
endif()

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -DAMIGA -Wall -Wextra -fomit-frame-pointer")

file(GLOB_RECURSE SOURCES src/*.c)
file(GLOB_RECURSE HEADERS src/*.h)

include_directories(${PROJECT_SOURCE_DIR}/src)

set(RES_DIR ${CMAKE_CURRENT_LIST_DIR}/res)
set(DATA_DIR ${CMAKE_CURRENT_BINARY_DIR}/data)
file(MAKE_DIRECTORY ${DATA_DIR})

# ACE - the bob manager is not used (the view is re-rendered every frame,
# scenery objects are draw-only masked blits), so no bob options here.
add_subdirectory(deps/ace)
include_directories(deps/ace/include)

set(TARGET_NAME ${PROJECT_NAME_LOWER})

set(GAME_LINKED ${TARGET_NAME}.elf)
set(GAME_EXE ${TARGET_NAME}.exe)
add_executable(${GAME_LINKED} ${SOURCES} ${HEADERS})
# libfixmath: inline fix16_add/sub without overflow checks in GAME code only
target_compile_definitions(${GAME_LINKED} PRIVATE FIXMATH_NO_OVERFLOW)
add_custom_command(TARGET ${GAME_LINKED} POST_BUILD
	COMMAND ${ELF2HUNK} ${GAME_LINKED} ${GAME_EXE}
)
add_custom_command(TARGET ${GAME_LINKED} POST_BUILD
	COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_BINARY_DIR}/dist
	COMMAND ${CMAKE_COMMAND} -E copy ${GAME_EXE} ${CMAKE_CURRENT_BINARY_DIR}/dist
	COMMAND ${CMAKE_COMMAND} -E copy_directory ${DATA_DIR} ${CMAKE_CURRENT_BINARY_DIR}/dist/data
)

target_link_libraries(${GAME_LINKED} ace)

# Assets
# Fonts (tools/make_font.py): 9-row small font with Latin-2 capitals, and
# the same glyphs scaled 2x for titles
convertFont(
	TARGET ${GAME_LINKED}
	SOURCE ${RES_DIR}/font_small DESTINATION ${DATA_DIR}/font.fnt
)
convertFont(
	TARGET ${GAME_LINKED}
	SOURCE ${RES_DIR}/font_big DESTINATION ${DATA_DIR}/font_big.fnt
)

# Language tables (tools/make_lang.py), copied as they are. configure_file
# re-runs CMake when a table changes.
file(GLOB LANG_FILES ${RES_DIR}/lang/*.dat)
foreach(LANG_FILE ${LANG_FILES})
	get_filename_component(LANG_NAME ${LANG_FILE} NAME_WE)
	configure_file(${LANG_FILE} ${DATA_DIR}/lang_${LANG_NAME}.dat COPYONLY)
endforeach()

# Far landscape panorama (tools/make_art.py): 1bpp, plane P0, colour from
# a copper gradient. Not interleaved - it is copied one plane at a time.
convertBitmaps(
	TARGET ${GAME_LINKED}
	PALETTE ${RES_DIR}/landscape/landscape.gpl
	SOURCES ${RES_DIR}/landscape/landscape.png
	DESTINATIONS ${DATA_DIR}/landscape.bm
)

# Snowy pines (tools/make_art.py): 2bpp frames stacked, not interleaved -
# plane 0 (body + mask) goes to P3, plane 1 (snow) to P1, one at a time.
convertBitmaps(
	TARGET ${GAME_LINKED}
	PALETTE ${RES_DIR}/trees/trees.gpl
	SOURCES ${RES_DIR}/trees/trees.png
	DESTINATIONS ${DATA_DIR}/trees.bm
)

# Sound effects (tools/make_sfx.py): 8-bit unsigned mono WAVs, converted for
# ptplayer (first word zeroed, length even, normalized by audio_conv).
file(MAKE_DIRECTORY ${DATA_DIR}/sfx)
foreach(SFX_NAME
	tick confirm back beep go takeoff land land_hard fall
	cheer cheer_big gasp ding
	jingle_title jingle_win jingle_podium
	wind ski
)
	convertAudio(
		TARGET ${GAME_LINKED}
		SOURCE ${RES_DIR}/sfx/${SFX_NAME}.wav
		DESTINATION ${DATA_DIR}/sfx/${SFX_NAME}.sfx
		PTPLAYER NORMALIZE
	)
endforeach()
