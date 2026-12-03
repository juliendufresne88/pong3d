cmake_minimum_required(VERSION 3.24)
project(Pong3D LANGUAGES C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Le cœur est pong3d.dll (même sources que core/Makefile, tournoi et CNO compris).
# L'exécutable ne voit que l'en-tête public, pas core/src.
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../core
    ${CMAKE_CURRENT_BINARY_DIR}/pong3d_core)

add_executable(Pong3D WIN32
    src/main.cpp
    src/renderer_d3d11.cpp
    src/audio_xaudio.cpp)

target_include_directories(Pong3D PRIVATE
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
# ole32 et uuid restent liés dans les deux cas.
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
target_link_libraries(Pong3D PRIVATE pong3d_core ${PG_WIN_LIBS})

set_target_properties(Pong3D PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

# Windows charge pong3d.dll à côté de l'exécutable.
add_custom_command(TARGET Pong3D POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        $<TARGET_FILE:pong3d_core>
        $<TARGET_FILE_DIR:Pong3D>
    VERBATIM)

message(STATUS "Pong 3D (squelette Windows) : client D3D11 encore en TODO")
