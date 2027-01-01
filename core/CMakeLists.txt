# Cœur C portable en bibliothèque partagée pong3d_core :
# pong3d_core.dll sous Windows, libpong3d_core.so sous Linux,
# libpong3d_core.dylib sous macOS. Les clients gardent leur lien statique.
# Pong3D.exe reste lié en statique : pong3d_core est un livrable SDK séparé.

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    cmake_minimum_required(VERSION 3.24)
    project(pong3d_core LANGUAGES C)
endif()

file(GLOB PG_CORE_SRCS CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/src/*.c)
file(GLOB PG_PUBLIC_HEADERS CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/include/*.h)
list(SORT PG_CORE_SRCS)
list(SORT PG_PUBLIC_HEADERS)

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
    DEPENDS ${PG_EXPORT_SCRIPT} ${PG_PUBLIC_HEADERS}
    COMMENT "Liste des symboles publics de pong3d_core"
    VERBATIM)

add_library(pong3d_core SHARED ${PG_CORE_SRCS})
add_custom_target(pong3d_core_exports DEPENDS ${PG_EXPORT_MAP} ${PG_EXPORT_DEF} ${PG_EXPORT_LIST})
add_dependencies(pong3d_core pong3d_core_exports)

set_target_properties(pong3d_core PROPERTIES
    OUTPUT_NAME pong3d_core
    C_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON
    POSITION_INDEPENDENT_CODE ON)
# MinGW préfixe « lib » par défaut. Le fichier livré est pong3d_core.dll.
if(WIN32)
    set_target_properties(pong3d_core PROPERTIES PREFIX "" IMPORT_PREFIX "")
endif()

target_include_directories(pong3d_core
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)

target_compile_features(pong3d_core PUBLIC c_std_11)
target_compile_definitions(pong3d_core PRIVATE PG_BUILD_DLL)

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
        # pong3d_core est en C seulement : pas de physx_ball.cpp ni de PhysX.
        # -static-libstdc++ serait ajouté si la DLL contenait du C++.
    endif()
elseif(APPLE)
    set_target_properties(pong3d_core PROPERTIES
        MACOSX_RPATH ON
        INSTALL_NAME_DIR "@rpath"
        BUILD_WITH_INSTALL_NAME_DIR ON)
    target_link_options(pong3d_core PRIVATE
        "LINKER:-exported_symbols_list,${PG_EXPORT_LIST}")
else()
    target_link_options(pong3d_core PRIVATE
        "LINKER:-soname,libpong3d_core.so.1"
        "LINKER:--version-script=${PG_EXPORT_MAP}")
endif()

find_library(PG_LIBM m)
if(PG_LIBM)
    target_link_libraries(pong3d_core PUBLIC ${PG_LIBM})
endif()
# flags.c décode l'atlas PNG. MinGW : lier libz.a pour que pong3d_core.dll
# n'exige pas zlib1.dll à côté, comme Pong3D.exe.
if(MINGW)
    find_library(PG_CORE_ZLIB NAMES libz.a z zlib
        PATHS /usr/x86_64-w64-mingw32/lib /usr/x86_64-w64-mingw32/lib64)
    find_path(PG_CORE_ZLIB_INCLUDE zlib.h PATHS /usr/x86_64-w64-mingw32/include)
    if(PG_CORE_ZLIB_INCLUDE)
        target_include_directories(pong3d_core PRIVATE ${PG_CORE_ZLIB_INCLUDE})
    endif()
    if(NOT PG_CORE_ZLIB)
        message(FATAL_ERROR "zlib introuvable : requis pour l'atlas des drapeaux")
    endif()
    target_link_libraries(pong3d_core PUBLIC ${PG_CORE_ZLIB})
else()
    target_link_libraries(pong3d_core PUBLIC z)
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
elseif(APPLE)
    target_link_options(pong3d_dll_smoke PRIVATE
        "LINKER:-rpath,@loader_path"
        "LINKER:-rpath,@executable_path")
else()
    target_link_libraries(pong3d_dll_smoke PRIVATE ${CMAKE_DL_LIBS})
    set_target_properties(pong3d_dll_smoke PROPERTIES
        BUILD_RPATH "$ORIGIN"
        INSTALL_RPATH "$ORIGIN")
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
