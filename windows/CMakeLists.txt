cmake_minimum_required(VERSION 3.24)
project(Pong3D LANGUAGES C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(PG_CORE
    ${CMAKE_CURRENT_SOURCE_DIR}/../core/src/game.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../core/src/scene.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../core/src/paddles.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../core/src/ball.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../core/src/intro.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../core/src/physics.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../core/src/ai.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../core/src/menu.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../core/src/font.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../core/src/math3d.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../core/src/mesh.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../core/src/audio.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../core/src/settings.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../core/src/world.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../core/src/pad.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../core/src/characters.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../core/src/net.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../core/src/ranking.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../core/src/arenas.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../core/src/briefing.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../core/src/crowd.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../core/src/glass.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../core/src/replay.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../core/src/tournament.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../core/src/noc.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../core/src/stands.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../core/src/drinks.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../core/src/faces.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../core/src/board.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../core/src/nibbles.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../core/src/nibbles_textes.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../core/src/commentateur.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../core/src/succes.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../core/src/joual.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../core/src/hud_layout.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../core/src/nibbles_guides.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../core/src/player_rig.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../core/src/flags.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../core/src/flags_atlas.c)

# Bibliothèque partagée pong3d_core.dll, en plus du lien statique de Pong3D.exe.
# Les clients actuels continuent de compiler les sources du cœur.
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../core
    ${CMAKE_CURRENT_BINARY_DIR}/pong3d_core)
set_target_properties(pong3d_core PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_BINARY_DIR}/bin"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/bin"
    RUNTIME_OUTPUT_DIRECTORY_RELWITHDEBINFO "${CMAKE_BINARY_DIR}/bin"
    RUNTIME_OUTPUT_DIRECTORY_MINSIZEREL "${CMAKE_BINARY_DIR}/bin"
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
    ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
set_target_properties(pong3d_dll_smoke PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_BINARY_DIR}/bin"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/bin"
    RUNTIME_OUTPUT_DIRECTORY_RELWITHDEBINFO "${CMAKE_BINARY_DIR}/bin"
    RUNTIME_OUTPUT_DIRECTORY_MINSIZEREL "${CMAKE_BINARY_DIR}/bin")

set(PG_GEN "${CMAKE_BINARY_DIR}/generated")
file(MAKE_DIRECTORY "${PG_GEN}")
if (NOT EXISTS "${PG_GEN}/version.gen.h")
    file(WRITE "${PG_GEN}/version.gen.h"
        "#pragma once\n#define PG_WIN_VERSION \"1.0.0-windows\"\n#define PG_WIN_GIT \"dev\"\n#define PG_WIN_VERSION_FULL PG_WIN_VERSION \"+\" PG_WIN_GIT\n")
endif()

add_executable(Pong3D WIN32
    src/main.cpp
    src/win_cli.c
    src/renderer_d3d11.cpp
    src/win_scene_arenas.cpp
    src/win_scene_chars.cpp
    src/win_scene_fx.cpp
    src/win_nibbles.cpp
    src/win_rackets.cpp
    src/win_logo.cpp
    src/win_hard.cpp
    src/lb_win.cpp
    src/win_tour.cpp
    src/audio_xaudio.cpp
    src/net_win.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../shared/audio/pg_clip.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../shared/audio/pg_sfx.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../shared/audio/pg_audio_fs.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../shared/audio/pg_limiter.c
    ${PG_CORE})

target_include_directories(Pong3D PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../core/include
    ${CMAKE_CURRENT_SOURCE_DIR}/../core/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/../shared/audio
    ${PG_GEN})

if (MSVC)
    target_compile_options(Pong3D PRIVATE /W3 /utf-8 /DUNICODE /D_UNICODE /DNOMINMAX)
    target_compile_definitions(Pong3D PRIVATE _CRT_SECURE_NO_WARNINGS _WIN32_WINNT=0x0601)
else()
    target_compile_options(Pong3D PRIVATE -Wall -Wextra -Wno-unused-parameter -DUNICODE -D_UNICODE -DNOMINMAX)
    target_compile_definitions(Pong3D PRIVATE _WIN32_WINNT=0x0601)
    # Le CRT MinGW cherche WinMain sauf avec -municode, qui branche wWinMain.
    target_link_options(Pong3D PRIVATE -municode)
endif()

# MSVC fournit xaudio2.lib. MinGW-w64 de cette image n'a pas toujours libxaudio2.a
# (seulement libxaudio2_8.a, qui tire une DLL absente de Windows 10).
# Dans ce cas le client charge XAudio2Create depuis xaudio2_9.dll.
# XInput est chargé à l'exécution (xinput1_4.dll, puis xinput9_1_0.dll).
# ole32 et uuid restent liés dans les deux cas. tournament.c et noc.c
# sont dans le Makefile du cœur mais pas ici : rien dans PG_CORE ne les
# appelle. crowd.c est ajouté quand l'audio s'en sert.
set(PG_WIN_LIBS d3d11 dxgi d3dcompiler ws2_32 windowscodecs ole32 uuid user32 gdi32 winmm winhttp)
if (MSVC)
    list(APPEND PG_WIN_LIBS xaudio2)
else()
    find_library(PG_XAUDIO2_LIB NAMES xaudio2)
    if (PG_XAUDIO2_LIB)
        list(APPEND PG_WIN_LIBS ${PG_XAUDIO2_LIB})
    else()
        target_compile_definitions(Pong3D PRIVATE PG_XAUDIO2_DYNAMIC=1)
        message(STATUS "Pong 3D : libxaudio2 introuvable, XAudio2Create via xaudio2_9.dll")
    endif()
endif()
# flags.c décode le PNG de l'atlas via zlib (même bibliothèque que le cœur).
# MinGW : préférer libz.a pour que l'exe n'exige pas zlib1.dll à côté.
if (MINGW)
    find_library(PG_ZLIB NAMES libz.a z zlib
        PATHS /usr/x86_64-w64-mingw32/lib /usr/x86_64-w64-mingw32/lib64)
    find_path(PG_ZLIB_INCLUDE zlib.h PATHS /usr/x86_64-w64-mingw32/include)
    if (PG_ZLIB_INCLUDE)
        target_include_directories(Pong3D PRIVATE ${PG_ZLIB_INCLUDE})
    endif()
else()
    find_package(ZLIB)
    if (ZLIB_FOUND)
        set(PG_ZLIB ZLIB::ZLIB)
    else()
        find_library(PG_ZLIB NAMES z zlib)
    endif()
endif()
if (NOT PG_ZLIB)
    message(FATAL_ERROR "zlib introuvable : requis pour l'atlas des drapeaux")
endif()
target_link_libraries(Pong3D PRIVATE ${PG_WIN_LIBS} ${PG_ZLIB})

set_target_properties(Pong3D PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_BINARY_DIR}/bin"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/bin"
    RUNTIME_OUTPUT_DIRECTORY_RELWITHDEBINFO "${CMAKE_BINARY_DIR}/bin"
    RUNTIME_OUTPUT_DIRECTORY_MINSIZEREL "${CMAKE_BINARY_DIR}/bin")

message(STATUS "Pong 3D Windows : client D3D11 + XAudio2 + XInput + Nibbles + classement + LAN")
