cmake_minimum_required(VERSION 3.22)

project(ny_fusion_monitor
        VERSION 0.12.0
        LANGUAGES CXX
)

# Rótulo de pré-lançamento (vazio quando for estável). A versão numérica é só PROJECT_VERSION.
# Exibição: "0.12.0 Alpha" / UI "v0.12.0 Alpha".
set(NY_VERSION_PRERELEASE "Alpha")
if(NY_VERSION_PRERELEASE)
    set(NY_VERSION_DISPLAY "${PROJECT_VERSION} ${NY_VERSION_PRERELEASE}")
else()
    set(NY_VERSION_DISPLAY "${PROJECT_VERSION}")
endif()
set(NY_VERSION_UI "v${NY_VERSION_DISPLAY}")
message(STATUS "NyFusion Monitor ${NY_VERSION_UI}")

# =========================
# C++ Standard
# =========================
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# =========================
# Output directories
# =========================
# Base directory
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/bin)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/bin)
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/bin)

# Per configuration (Debug / Release / etc)
foreach(CONFIG Debug Release RelWithDebInfo MinSizeRel)
    string(TOUPPER ${CONFIG} CONFIG_UPPER)

    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_${CONFIG_UPPER}
            ${CMAKE_SOURCE_DIR}/bin/${CONFIG})

    set(CMAKE_LIBRARY_OUTPUT_DIRECTORY_${CONFIG_UPPER}
            ${CMAKE_SOURCE_DIR}/bin/${CONFIG})

    set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY_${CONFIG_UPPER}
            ${CMAKE_SOURCE_DIR}/bin/${CONFIG})
endforeach()

# =========================
# Global compile options
# =========================
if (MSVC)
    add_compile_options(/W4 /permissive-)
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# =========================
# Qt 6 (prefix automático no macOS)
# =========================
# find_package(Qt6) ocorre em src/ui. O instalador oficial (~/Qt/6.x/macos)
# normalmente não está no CMAKE_PREFIX_PATH, então o CLion falha com
# "Could not find ... Qt6Config.cmake". Só acrescentamos prefixos que
# realmente contenham Qt6Config.cmake; não sobrescrevemos Qt6_DIR nem
# CMAKE_PREFIX_PATH já definidos pelo usuário. Homebrew "qt" pode ser
# Qt5 — só entra se o config do Qt6 existir. Prefixo do conda NÃO é
# adicionado (costuma ter qmake/Qt5 que confunde o find_package).
function(ny_try_add_qt6_prefix dir)
    if(NOT dir)
        return()
    endif()
    set(_cfg "")
    if(EXISTS "${dir}/lib/cmake/Qt6/Qt6Config.cmake")
        set(_cfg "${dir}")
    elseif(EXISTS "${dir}/Qt6Config.cmake")
        get_filename_component(_cfg "${dir}/../../.." ABSOLUTE)
    endif()
    if(_cfg)
        list(FIND CMAKE_PREFIX_PATH "${_cfg}" _already)
        if(_already EQUAL -1)
            list(APPEND CMAKE_PREFIX_PATH "${_cfg}")
            set(CMAKE_PREFIX_PATH "${CMAKE_PREFIX_PATH}" PARENT_SCOPE)
        endif()
    endif()
endfunction()

if(APPLE)
    if(DEFINED ENV{Qt6_DIR} AND NOT Qt6_DIR)
        set(Qt6_DIR "$ENV{Qt6_DIR}" CACHE PATH "Diretório com Qt6Config.cmake")
    endif()
    if(NOT Qt6_DIR)
        file(GLOB _ny_official_qt
            "$ENV{HOME}/Qt/6.*/macos"
            "$ENV{HOME}/Qt/6.*/clang_64")
        if(_ny_official_qt)
            list(SORT _ny_official_qt COMPARE NATURAL ORDER DESCENDING)
            foreach(_p IN LISTS _ny_official_qt)
                ny_try_add_qt6_prefix("${_p}")
            endforeach()
        endif()
        foreach(_brew_bin IN ITEMS /usr/local/bin/brew /opt/homebrew/bin/brew)
            if(EXISTS "${_brew_bin}")
                foreach(_formula IN ITEMS qt@6 qt)
                    execute_process(
                        COMMAND "${_brew_bin}" --prefix "${_formula}"
                        OUTPUT_VARIABLE _brew_qt
                        OUTPUT_STRIP_TRAILING_WHITESPACE
                        ERROR_QUIET)
                    ny_try_add_qt6_prefix("${_brew_qt}")
                endforeach()
                break()
            endif()
        endforeach()
        ny_try_add_qt6_prefix("/usr/local/opt/qt6")
        ny_try_add_qt6_prefix("/usr/local/opt/qt")
        ny_try_add_qt6_prefix("/opt/homebrew/opt/qt6")
        ny_try_add_qt6_prefix("/opt/homebrew/opt/qt@6")
    endif()
    if(CMAKE_PREFIX_PATH)
        list(REMOVE_DUPLICATES CMAKE_PREFIX_PATH)
        set(CMAKE_PREFIX_PATH "${CMAKE_PREFIX_PATH}" CACHE STRING "Prefixos CMake (inclui Qt6 no macOS)" FORCE)
        message(STATUS "Qt 6: CMAKE_PREFIX_PATH=${CMAKE_PREFIX_PATH}")
    endif()
endif()

# =========================
# Subprojects
# =========================
add_subdirectory(src)
