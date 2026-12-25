cmake_minimum_required(VERSION 3.20)
project(digit-recomp C)
if(WIN32)
  enable_language(RC)
endif()

# The game's code is translated from your own copy of the original program.
set(MAIN_EXE "${CMAKE_SOURCE_DIR}/game/MAIN.EXE" CACHE FILEPATH "MAIN.EXE from the original Dig It!")
if(NOT EXISTS "${MAIN_EXE}")
  message(FATAL_ERROR "MAIN.EXE not found at ${MAIN_EXE}. Pass -DMAIN_EXE=/path/to/MAIN.EXE.")
endif()
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
set(CMAKE_C_STANDARD 11)

find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(GEN "${CMAKE_BINARY_DIR}/generated")
set(GEN_SOURCES ${GEN}/table.c)
foreach(i RANGE 7)
  list(APPEND GEN_SOURCES ${GEN}/game${i}.c)
endforeach()
add_custom_command(
  OUTPUT ${GEN_SOURCES} ${GEN}/game.h
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/recomp.py ${MAIN_EXE} ${GEN}
  DEPENDS ${MAIN_EXE} tools/recomp.py tools/config.py tools/ne.py
  COMMENT "Translating MAIN.EXE to C")

add_library(game STATIC ${GEN_SOURCES} src/host.c src/audio.c src/data.c src/music.c src/scene.c src/settings.c src/play.c src/title.c src/cave.c third_party/nuked/opl3.c)
target_include_directories(game PUBLIC src ${GEN})
if(NOT MSVC)
  target_compile_options(game PRIVATE -fwrapv -fno-strict-aliasing -w)
endif()
if(UNIX)
  target_link_libraries(game PUBLIC m)
endif()

add_executable(digit-headless src/platform_headless.c)
target_link_libraries(digit-headless game)

option(HEADLESS_ONLY "Build only the test program, without SDL" OFF)
if(NOT HEADLESS_ONLY)
  find_package(SDL3 3.4 CONFIG QUIET)
  if(NOT SDL3_FOUND)
    include(FetchContent)
    set(SDL_SHARED OFF CACHE BOOL "" FORCE)
    set(SDL_STATIC ON CACHE BOOL "" FORCE)
    set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(SDL3
      URL https://github.com/libsdl-org/SDL/releases/download/release-3.4.22/SDL3-3.4.22.tar.gz
      URL_HASH SHA256=60311d7eb782ba4db8dcf29c01c25e04071973a464a31dd96016dcdbe3ec9427)
    FetchContent_MakeAvailable(SDL3)
  endif()
  set(FONTS ${CMAKE_SOURCE_DIR}/third_party/fonts)
  add_custom_command(
    OUTPUT ${GEN}/fonts.c
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/embed.py ${GEN}/fonts.c font_body=${FONTS}/Nunito.ttf font_title=${FONTS}/LilitaOne.ttf icon_png=${CMAKE_SOURCE_DIR}/res/icon.png logo_png=${CMAKE_SOURCE_DIR}/res/logo.png
    DEPENDS tools/embed.py res/icon.png res/logo.png ${FONTS}/Nunito.ttf ${FONTS}/LilitaOne.ttf ${GEN}/game.h)
  add_executable(digit WIN32 src/platform_sdl.c src/launcher.c src/ui.c src/backdrop.c src/zip.c ${GEN}/fonts.c)
  target_include_directories(digit PRIVATE third_party/stb)
  if(WIN32)
    target_sources(digit PRIVATE res/digit.rc)
  elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_sources(digit PRIVATE src/oldlibc.c)
    set_source_files_properties(src/oldlibc.c PROPERTIES COMPILE_OPTIONS "-fno-builtin")
  endif()
  if(TARGET SDL3::SDL3-static)
    target_link_libraries(digit game SDL3::SDL3-static)
  else()
    target_link_libraries(digit game SDL3::SDL3)
  endif()
  if(MINGW)
    target_link_options(digit PRIVATE -static)
  endif()
endif()
