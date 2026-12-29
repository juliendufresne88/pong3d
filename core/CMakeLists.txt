# Cœur C portable en bibliothèque partagée pong3d_core :
# pong3d_core.dll sous Windows, libpong3d_core.so sous Linux,
# libpong3d_core.dylib sous macOS. Les clients gardent leur lien statique.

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
    src/crowd.c
    src/glass.c
    src/replay.c
    src/stands.c
    src/drinks.c
    src/faces.c
    src/board.c
    src/nibbles.c
    src/nibbles_textes.c
    src/commentateur.c
    src/succes.c
    src/joual.c
    src/nibbles_guides.c
    src/player_rig.c)

find_package(Python3 COMPONENTS Interpreter REQUIRED)

set(PG_EXPORT_SCRIPT ${CMAKE_CURRENT_SOURCE_DIR}/tools/list_public_symbols.py)
set(PG_EXPORT_MAP ${CMAKE_CURRENT_BINARY_DIR}/pong3d_core.map)
set(PG_EXPORT_DEF ${CMAKE_CURRENT_BINARY_DIR}/pong3d_core.def)
set(PG_EXPORT_LIST ${CMAKE_CURRENT_BINARY_DIR}/pong3d_core.exp)

add_custom_command(
    OUTPUT ${PG_EXPORT_MAP} ${PG_EXPORT_DEF} ${PG_EXPORT_LIST}
    COMMAND ${Python3_EXECUTABLE} ${PG_EXPORT_SCRIPT} --format map --headers ${CMAKE_CURRENT_SOURCE_DIR}/include --output ${PG_EXPORT_MAP}
    COMMAND ${Python3_EXECUTABLE} ${PG_EXPORT_SCRIPT} --format def --headers ${CMAKE_CURRENT_SOURCE_DIR}/include --output ${PG_EXPORT_DEF}
    COMMAND ${Python3_EXECUTABLE} ${PG_EXPORT_SCRIPT} --format exp --headers ${CMAKE_CURRENT_SOURCE_DIR}/include --output ${PG_EXPORT_LIST}
    DEPENDS ${PG_EXPORT_SCRIPT}
            ${CMAKE_CURRENT_SOURCE_DIR}/include/pong3d.h
            ${CMAKE_CURRENT_SOURCE_DIR}/include/pg_nibbles.h
            ${CMAKE_CURRENT_SOURCE_DIR}/include/pg_nibbles_guides.h
            ${CMAKE_CURRENT_SOURCE_DIR}/include/pg_player_rig.h
            ${CMAKE_CURRENT_SOURCE_DIR}/include/pg_commentateur.h
            ${CMAKE_CURRENT_SOURCE_DIR}/include/pg_succes.h
            ${CMAKE_CURRENT_SOURCE_DIR}/include/pg_joual.h
    COMMENT "Liste des symboles publics de pong3d_core"
    VERBATIM)

add_library(pong3d_core SHARED ${PG_CORE_SRCS})
add_custom_target(pong3d_core_exports DEPENDS ${PG_EXPORT_MAP} ${PG_EXPORT_DEF} ${PG_EXPORT_LIST})
add_dependencies(pong3d_core pong3d_core_exports)

set_target_properties(pong3d_core PROPERTIES
    OUTPUT_NAME pong3d_core
    C_VISIBILITY_PRESET default
    POSITION_INDEPENDENT_CODE ON)
# MinGW préfixe « lib » par défaut. Le fichier livré est pong3d_core.dll.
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

if(WIN32)
    set_source_files_properties(${PG_EXPORT_DEF} PROPERTIES GENERATED TRUE)
    target_sources(pong3d_core PRIVATE ${PG_EXPORT_DEF})
    if(MINGW)
        target_link_options(pong3d_core PRIVATE -static-libgcc)
    endif()
elseif(APPLE)
    target_link_options(pong3d_core PRIVATE
        "LINKER:-exported_symbols_list,${PG_EXPORT_LIST}")
else()
    target_link_options(pong3d_core PRIVATE
        "LINKER:--version-script=${PG_EXPORT_MAP}")
endif()

find_library(PG_LIBM m)
if(PG_LIBM)
    target_link_libraries(pong3d_core PUBLIC ${PG_LIBM})
endif()

# dll_smoke charge la bibliothèque à l'exécution, sans lien d'import.
add_executable(pong3d_dll_smoke tests/dll_smoke.c)
target_include_directories(pong3d_dll_smoke PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_features(pong3d_dll_smoke PRIVATE c_std_11)
if(NOT MSVC)
    target_compile_options(pong3d_dll_smoke PRIVATE -Wall -Wextra -Werror)
endif()
if(WIN32)
    if(MINGW)
        target_link_options(pong3d_dll_smoke PRIVATE -static-libgcc)
    endif()
elseif(NOT APPLE)
    target_link_libraries(pong3d_dll_smoke PRIVATE ${CMAKE_DL_LIBS})
endif()
add_dependencies(pong3d_dll_smoke pong3d_core)
add_custom_command(TARGET pong3d_dll_smoke POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        $<TARGET_FILE:pong3d_core>
        $<TARGET_FILE_DIR:pong3d_dll_smoke>
    VERBATIM)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    enable_testing()
    add_test(NAME dll_smoke
        COMMAND pong3d_dll_smoke $<TARGET_FILE:pong3d_core>)
endif()
