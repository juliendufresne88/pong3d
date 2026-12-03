# Cœur C portable en bibliothèque partagée : pong3d.dll sous Windows,
# libpong3d.so ailleurs. Les clients ne compilent plus ces sources.

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    cmake_minimum_required(VERSION 3.24)
    project(pong3d_core LANGUAGES C)
endif()

set(PG_CORE_SRCS
    src/game.c
    src/scene.c
    src/paddles.c
    src/ball.c
    src/intro.c
    src/physics.c
    src/ai.c
    src/menu.c
    src/font.c
    src/math3d.c
    src/mesh.c
    src/audio.c
    src/settings.c
    src/world.c
    src/pad.c
    src/characters.c
    src/net.c
    src/ranking.c
    src/arenas.c
    src/briefing.c
    src/tournament.c
    src/noc.c
    src/crowd.c)

set(CMAKE_WINDOWS_EXPORT_ALL_SYMBOLS ON)

add_library(pong3d_core SHARED ${PG_CORE_SRCS})

set_target_properties(pong3d_core PROPERTIES
    OUTPUT_NAME pong3d
    C_VISIBILITY_PRESET default)
# MinGW préfixe « lib » par défaut. Le fichier livré est pong3d.dll.
if(WIN32)
    set_target_properties(pong3d_core PROPERTIES PREFIX "" IMPORT_PREFIX "")
endif()

target_include_directories(pong3d_core
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)

target_compile_features(pong3d_core PUBLIC c_std_11)

if(NOT MSVC)
    target_compile_options(pong3d_core PRIVATE -Wall -Wextra -Werror)
else()
    target_compile_options(pong3d_core PRIVATE /W3 /utf-8)
    target_compile_definitions(pong3d_core PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

find_library(PG_LIBM m)
if(PG_LIBM)
    target_link_libraries(pong3d_core PUBLIC ${PG_LIBM})
endif()

# Vérification autonome : le chargeur dynamique voit l'API publique
# (intro, tournoi, CNO). Le client Windows ne construit pas cet outil.
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    add_executable(pong3d_dll_smoke tests/dll_smoke.c)
    target_link_libraries(pong3d_dll_smoke PRIVATE pong3d_core)
    add_custom_command(TARGET pong3d_dll_smoke POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:pong3d_core>
            $<TARGET_FILE_DIR:pong3d_dll_smoke>
        VERBATIM)
    enable_testing()
    add_test(NAME dll_smoke COMMAND pong3d_dll_smoke)
endif()
