# Pong 3D — port portable SDL2 + OpenGL 3.3 (Windows, Linux, macOS)
cmake_minimum_required(VERSION 3.13)
project(Pong3DPort C)
set(CMAKE_C_STANDARD 11)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

set(CORE_SRC
  core-snapshot/src/game.c
  core-snapshot/src/scene.c
  core-snapshot/src/paddles.c
  core-snapshot/src/ball.c
  core-snapshot/src/intro.c
  core-snapshot/src/physics.c
  core-snapshot/src/ai.c
  core-snapshot/src/menu.c
  core-snapshot/src/font.c
  core-snapshot/src/math3d.c
  core-snapshot/src/mesh.c
  core-snapshot/src/audio.c
  core-snapshot/src/settings.c
  core-snapshot/src/world.c
  core-snapshot/src/pad.c
  core-snapshot/src/characters.c
  core-snapshot/src/net.c
  core-snapshot/src/ranking.c
  core-snapshot/src/arenas.c
  core-snapshot/src/briefing.c
  core-snapshot/src/tournament.c
  core-snapshot/src/noc.c
  core-snapshot/src/crowd.c)
set(PORT_SRC ${CMAKE_CURRENT_SOURCE_DIR}/src/main.c)

# SDL2 : paquet système (Linux), Homebrew / framework (macOS), ou SDL2-devel-mingw (Windows) via -DSDL2_DIR=...
find_package(SDL2 REQUIRED)
option(PONG3D_SDL_STATIC "Lier SDL2 en statique (Linux distribuable)" OFF)
option(PONG3D_OLD_GLIBC "Linux : viser glibc 2.34+ (binaire distribuable)" ON)

function(pong3d_target name)
  add_executable(${name} ${ARGN} ${PORT_SRC} ${CORE_SRC})
  target_include_directories(${name} PRIVATE core-snapshot/include src)
  if(TARGET SDL2::SDL2main)
    target_link_libraries(${name} PRIVATE SDL2::SDL2main)
  endif()
  if(PONG3D_SDL_STATIC AND TARGET SDL2::SDL2-static)
    target_link_libraries(${name} PRIVATE SDL2::SDL2-static)
  elseif(TARGET SDL2::SDL2)
    target_link_libraries(${name} PRIVATE SDL2::SDL2)
  else()
    target_include_directories(${name} PRIVATE ${SDL2_INCLUDE_DIRS})
    target_link_libraries(${name} PRIVATE ${SDL2_LIBRARIES})
  endif()
  if(NOT WIN32)
    target_link_libraries(${name} PRIVATE m)
  endif()
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND PONG3D_OLD_GLIBC)
    target_compile_options(${name} PRIVATE -include ${CMAKE_CURRENT_SOURCE_DIR}/src/glibc_compat.h)
    target_sources(${name} PRIVATE src/glibc_wrap.c)
    set_source_files_properties(src/glibc_wrap.c PROPERTIES COMPILE_OPTIONS "-std=c11;-U_GNU_SOURCE;-D_POSIX_C_SOURCE=200809L")
    target_link_options(${name} PRIVATE -Wl,--wrap=fmod -Wl,--wrap=fmodf)
    set_target_properties(${name} PROPERTIES BUILD_RPATH "$ORIGIN/lib" INSTALL_RPATH "$ORIGIN/lib")
  endif()
  if(MINGW)
    target_link_options(${name} PRIVATE -static-libgcc -static)
  endif()
endfunction()

if(WIN32)
  pong3d_target(Pong3D WIN32)          # fenêtre seule
  pong3d_target(Pong3D-console)        # même jeu + console (mesures --bench)
else()
  pong3d_target(pong3d)
endif()
