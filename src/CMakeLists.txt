add_subdirectory(core)
add_subdirectory(domain)
add_subdirectory(application)
add_subdirectory(infrastructure)
add_subdirectory(ui)

# Hook de LD_PRELOAD — libny_fps_hook.so (conta frames de jogos)
if (UNIX AND NOT APPLE)
    add_subdirectory(hook)
endif()

# Versão gerada a partir do CMakeLists da raiz (ny_version.hpp / ny_version_win.h).
set(NY_GENERATED_DIR "${CMAKE_BINARY_DIR}/generated")
file(MAKE_DIRECTORY "${NY_GENERATED_DIR}")
configure_file("${CMAKE_CURRENT_SOURCE_DIR}/ny_version.hpp.in" "${NY_GENERATED_DIR}/ny_version.hpp" @ONLY)
configure_file("${CMAKE_CURRENT_SOURCE_DIR}/ny_version_win.h.in" "${NY_GENERATED_DIR}/ny_version_win.h" @ONLY)

add_executable(ny_fusion_monitor
        main.cpp
  )

target_link_libraries(ny_fusion_monitor
        PRIVATE
        ny_application
        ny_infrastructure
        ny_ui
)

target_include_directories(ny_fusion_monitor
        PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${NY_GENERATED_DIR}
)

# Windows: o executável é GUI (sem janela de console). Os logs vão para arquivo;
# use --console se quiser uma janela de console sob demanda.
if(WIN32)
    set_target_properties(ny_fusion_monitor PROPERTIES WIN32_EXECUTABLE TRUE)
    # Ícone do .exe (Explorer/atalhos/janelas) + informações de versão.
    target_sources(ny_fusion_monitor PRIVATE ny_fusion_monitor.rc)
    set_property(SOURCE ny_fusion_monitor.rc APPEND PROPERTY INCLUDE_DIRECTORIES "${NY_GENERATED_DIR}")
endif()

# ============================================================
# WINDOWS: aviso de licença do Intel PresentMon (MIT) junto do binário
# ============================================================
if(WIN32 AND NY_PRESENTMON_LICENSE_FILE AND EXISTS "${NY_PRESENTMON_LICENSE_FILE}")
    add_custom_command(TARGET ny_fusion_monitor POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:ny_fusion_monitor>/licenses"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${NY_PRESENTMON_LICENSE_FILE}"
                "$<TARGET_FILE_DIR:ny_fusion_monitor>/licenses/PresentMon-LICENSE.txt"
        VERBATIM)
endif()

# ============================================================
# WINDOWS: módulos PawnIO (opcional)
# ============================================================
# Baixa os módulos assinados IntelMSR.bin e LpcIO.bin (projeto PawnIO.Modules,
# LGPL-2.1) e copia para <bin>/pawnio/. Isso NÃO instala o driver PawnIO:
# sem o driver (PawnIO_setup.exe, instalado pelo usuário) os módulos são ignorados.
if(WIN32)
    option(NY_FETCH_PAWNIO_MODULES "Baixar os modulos PawnIO (IntelMSR/LpcIO) para bin/pawnio" ON)
    if(NY_FETCH_PAWNIO_MODULES)
        set(NY_PAWNIO_MODULES_VERSION "0.2.12")
        set(NY_PAWNIO_MODULES_SHA256 "09698897ce19b92f1043a2e322cfcf0b1fe823e0b576971b178a65244fb0af9d")
        set(_pawnio_dir "${CMAKE_BINARY_DIR}/_deps/pawnio-modules/${NY_PAWNIO_MODULES_VERSION}")
        set(_pawnio_zip "${_pawnio_dir}/release.zip")
        if(NOT EXISTS "${_pawnio_dir}/IntelMSR.bin" OR NOT EXISTS "${_pawnio_dir}/LpcIO.bin")
            string(REPLACE "." "_" _pawnio_ver_us "${NY_PAWNIO_MODULES_VERSION}")
            file(DOWNLOAD
                "https://github.com/namazso/PawnIO.Modules/releases/download/${NY_PAWNIO_MODULES_VERSION}/release_${_pawnio_ver_us}.zip"
                "${_pawnio_zip}"
                EXPECTED_HASH SHA256=${NY_PAWNIO_MODULES_SHA256}
                STATUS _pawnio_status)
            list(GET _pawnio_status 0 _pawnio_code)
            if(_pawnio_code EQUAL 0)
                file(ARCHIVE_EXTRACT INPUT "${_pawnio_zip}" DESTINATION "${_pawnio_dir}"
                     PATTERNS IntelMSR.bin LpcIO.bin COPYING)
                file(REMOVE "${_pawnio_zip}")
            else()
                message(WARNING "[PawnIO] Falha ao baixar os modulos: ${_pawnio_status}")
            endif()
        endif()
        if(EXISTS "${_pawnio_dir}/IntelMSR.bin" AND EXISTS "${_pawnio_dir}/LpcIO.bin")
            add_custom_command(TARGET ny_fusion_monitor POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:ny_fusion_monitor>/pawnio"
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                        "${_pawnio_dir}/IntelMSR.bin" "${_pawnio_dir}/LpcIO.bin" "${_pawnio_dir}/COPYING"
                        "$<TARGET_FILE_DIR:ny_fusion_monitor>/pawnio/"
                VERBATIM)
            message(STATUS "[PawnIO] Modulos ${NY_PAWNIO_MODULES_VERSION} serao copiados para bin/pawnio")
        endif()
    endif()
endif()
