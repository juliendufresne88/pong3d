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
    ${CMAKE_CURRENT_SOURCE_DIR}/../core/src/replay.c)

add_executable(Pong3D WIN32
    src/main.cpp
    src/renderer_d3d11.cpp
    src/audio_xaudio.cpp
    ${PG_CORE})

target_include_directories(Pong3D PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../core/include
    ${CMAKE_CURRENT_SOURCE_DIR}/../core/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src)

if (MSVC)
    target_compile_options(Pong3D PRIVATE /W3 /utf-8 /DUNICODE /D_UNICODE)
    target_compile_definitions(Pong3D PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(Pong3D PRIVATE -Wall -Wextra)
    # Le CRT MinGW cherche WinMain sauf avec -municode, qui branche wWinMain.
    target_link_options(Pong3D PRIVATE -municode)
endif()

# MSVC fournit xaudio2.lib. MinGW-w64 de cette image n'a pas libxaudio2.a
# (seulement libxaudio2_8.a, qui tire une DLL absente de Windows 10).
# Dans ce cas le client charge XAudio2Create depuis xaudio2_9.dll.
# ole32 et uuid restent liés dans les deux cas. tournament.c et noc.c
# sont dans le Makefile du cœur mais pas ici : rien dans PG_CORE ne les
# appelle. crowd.c est ajouté quand l'audio s'en sert.
set(PG_WIN_LIBS d3d11 dxgi d3dcompiler ole32 uuid)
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
target_link_libraries(Pong3D PRIVATE ${PG_WIN_LIBS})

set_target_properties(Pong3D PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

message(STATUS "Pong 3D (squelette Windows) : client D3D11 encore en TODO")
