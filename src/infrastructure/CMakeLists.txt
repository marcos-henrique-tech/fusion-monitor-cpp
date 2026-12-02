add_library(ny_infrastructure STATIC)

# ============================================================
# COMMON (compilado em todas as plataformas)
# ============================================================

target_sources(ny_infrastructure PRIVATE
        common/ISensor.hpp
        common/cpu/ICpuFrequencySensor.hpp
        common/cpu/ICpuPowerSensor.hpp
        common/cpu/ICpuTemperatureSensor.hpp
        common/cpu/ICpuUsageSensor.hpp
        common/cpu/CpuSensorMath.hpp
        common/gpu/IGpuDriverSensor.hpp
        common/gpu/IGpuFeatureSensor.hpp
        common/gpu/IGpuFrequencySensor.hpp
        common/gpu/IGpuMemorySensor.hpp
        common/gpu/IGpuPowerSensor.hpp
        common/gpu/IGpuTemperatureSensor.hpp
        common/gpu/IGpuUtilizationSensor.hpp
        common/gpu/IGpuSensor.hpp
        common/IMemorySensor.hpp
        common/frame/IFrameMetricsBackend.hpp
        common/frame/FrameTargetPolicy.hpp
        common/frame/FrameMetricsBackendFactory.cpp
        ../common/Logger.cpp

        stub/factory/StubProviderFactory.cpp
        stub/factory/StubProviderFactory.hpp

        stub/providers/StubCPUProvider.cpp
        stub/providers/StubCPUProvider.hpp
        stub/providers/StubGPUProvider.cpp
        stub/providers/StubGPUProvider.hpp
        stub/providers/StubMemoryProvider.cpp
        stub/providers/StubMemoryProvider.hpp
)

# ============================================================
# LINUX
# ============================================================

if(UNIX AND NOT APPLE)

    target_sources(ny_infrastructure PRIVATE
            linux/GpuVendorDetector.hpp
            linux/GpuVendorDetector.cpp
            linux/factory/LinuxProviderFactory.cpp
            linux/factory/LinuxProviderFactory.hpp

            linux/providers/LinuxCPUProvider.cpp
            linux/providers/LinuxCPUProvider.hpp
            linux/providers/LinuxGPUProvider.cpp
            linux/providers/LinuxGPUProvider.hpp
            linux/providers/LinuxMemoryProvider.cpp
            linux/providers/LinuxMemoryProvider.hpp

            linux/sensors/cpu/LinuxCpuFrequencySensor.cpp
            linux/sensors/cpu/LinuxCpuFrequencySensor.hpp
            linux/sensors/cpu/LinuxCpuTemperatureSensor.cpp
            linux/sensors/cpu/LinuxCpuTemperatureSensor.hpp
            linux/sensors/cpu/LinuxCpuUsageSensor.cpp
            linux/sensors/cpu/LinuxCpuUsageSensor.hpp
            linux/sensors/ram/LinuxMemorySensor.cpp
            linux/sensors/ram/LinuxMemorySensor.hpp
            linux/sensors/gpu/LinuxRadeonGpuSensor.cpp
            linux/sensors/gpu/LinuxRadeonGpuSensor.hpp
            linux/sensors/gpu/LinuxIntelGpuSensor.cpp
            linux/sensors/gpu/LinuxIntelGpuSensor.hpp
            linux/sensors/gpu/LinuxNvidiaGpuSensor.cpp
            linux/sensors/gpu/LinuxNvidiaGpuSensor.hpp

            linux/readers/LinuxRaplPowerReader.cpp
            linux/readers/LinuxRaplPowerReader.hpp
            linux/readers/ProcStatReader.cpp
            linux/readers/ProcStatReader.hpp
            linux/readers/IntelReader.cpp
            linux/readers/IntelReader.hpp
            linux/readers/RadeonReader.cpp
            linux/readers/RadeonReader.hpp
            linux/readers/NvidiaReader.cpp
            linux/readers/NvidiaReader.hpp
    )

endif()

# ============================================================
# WINDOWS
# ============================================================

if(WIN32)

    target_sources(ny_infrastructure PRIVATE
            windows/factory/WindowsProviderFactory.cpp
            windows/factory/WindowsProviderFactory.hpp

            windows/providers/WindowsCpuProvider.cpp
            windows/providers/WindowsCpuProvider.hpp
            windows/providers/WindowsGpuProvider.cpp
            windows/providers/WindowsGpuProvider.hpp
            windows/providers/WindowsMemoryProvider.cpp
            windows/providers/WindowsMemoryProvider.hpp

            windows/sensors/cpu/WindowsCpuUsageSensor.cpp
            windows/sensors/cpu/WindowsCpuUsageSensor.hpp
            windows/sensors/cpu/WindowsCpuFrequencySensor.cpp
            windows/sensors/cpu/WindowsCpuFrequencySensor.hpp
            windows/sensors/cpu/WindowsCpuTemperatureSensor.cpp
            windows/sensors/cpu/WindowsCpuTemperatureSensor.hpp
            windows/sensors/cpu/WindowsCpuInfoSensor.cpp
            windows/sensors/cpu/WindowsCpuInfoSensor.hpp

            windows/sensors/ram/WindowsMemorySensor.cpp
            windows/sensors/ram/WindowsMemorySensor.hpp

            windows/readers/cpu/SystemTimesReader.cpp
            windows/readers/cpu/SystemTimesReader.hpp
            windows/readers/cpu/PdhCpuReader.cpp
            windows/readers/cpu/PdhCpuReader.hpp
            windows/readers/cpu/ProcessorPowerReader.cpp
            windows/readers/cpu/ProcessorPowerReader.hpp
            windows/readers/cpu/PdhProcessorFrequencyReader.cpp
            windows/readers/cpu/PdhProcessorFrequencyReader.hpp
            windows/readers/cpu/PdhThermalZoneReader.cpp
            windows/readers/cpu/PdhThermalZoneReader.hpp
            windows/readers/cpu/ProcessorTimesReader.cpp
            windows/readers/cpu/ProcessorTimesReader.hpp
            windows/readers/cpu/RegistryCpuReader.cpp
            windows/readers/cpu/RegistryCpuReader.hpp
            windows/readers/cpu/LogicalProcessorReader.cpp
            windows/readers/cpu/LogicalProcessorReader.hpp
            windows/readers/cpu/WindowsCpuInfoReader.cpp
            windows/readers/cpu/WindowsCpuInfoReader.hpp
            windows/readers/cpu/WindowsMemoryReader.cpp
            windows/readers/cpu/WindowsMemoryReader.hpp
            windows/readers/cpu/WmiTemperatureReader.cpp
            windows/readers/cpu/WmiTemperatureReader.hpp
            windows/readers/cpu/KernelCpuTempReader.hpp
            windows/readers/cpu/KernelCpuTempReader.cpp
            windows/readers/cpu/ThermGuardCpuReader.cpp
            windows/readers/cpu/ThermGuardCpuReader.hpp
            windows/readers/cpu/ThermGuardIoctls.hpp

            # Sensores de baixo nível (temperatura DTS, consumo RAPL, fans Super I/O)
            windows/lowlevel/ICpuLowLevelBackend.hpp
            windows/lowlevel/CpuLowLevelService.cpp
            windows/lowlevel/CpuLowLevelService.hpp
            windows/lowlevel/CpuTopology.cpp
            windows/lowlevel/CpuTopology.hpp
            windows/lowlevel/ThermGuardBackend.cpp
            windows/lowlevel/ThermGuardBackend.hpp
            windows/lowlevel/PawnIoBackend.cpp
            windows/lowlevel/PawnIoBackend.hpp
            windows/lowlevel/LhmWmiBackend.cpp
            windows/lowlevel/LhmWmiBackend.hpp
    )

    # pdh: contadores de desempenho (frequência atual por CPU)
    # dxgi: identificação da GPU (nome, VRAM, driver)
    # wbemuuid/ole32/oleaut32: WMI (zona térmica ACPI e LibreHardwareMonitor)
    target_link_libraries(ny_infrastructure PRIVATE pdh dxgi wbemuuid ole32 oleaut32)

    # --------------------------------------------------------
    # FPS / frametime / API gráfica: Intel PresentMon (PresentData, MIT)
    # --------------------------------------------------------
    # Usa a biblioteca PresentData EM PROCESSO (sessão ETW realtime própria).
    # NÃO usa nem instala o PresentMonService. Os fontes MIT são baixados no
    # configure (commit fixo da tag v2.6.0) para o diretório de build e nunca
    # são versionados. Os headers de CommonUtilities que puxariam o SDK/serviço
    # são substituídos por shims mínimos (windows/frame/presentmon_shim).
    # Em runtime: administrador ou grupo "Usuários de log de desempenho".
    option(NY_ENABLE_PRESENTMON "FPS/frametime via Intel PresentMon PresentData (ETW em processo, MIT)" ON)

    target_sources(ny_infrastructure PRIVATE
            windows/frame/ProcessGraphicsApiDetector.cpp
            windows/frame/ProcessGraphicsApiDetector.hpp
    )

    if(NY_ENABLE_PRESENTMON)
        set(NY_PRESENTMON_VERSION "2.6.0")
        set(NY_PRESENTMON_COMMIT  "e13fce6acdb55a808fd8318175a56863e532d95f")
        set(NY_PRESENTMON_URL     "https://raw.githubusercontent.com/GameTechDev/PresentMon/${NY_PRESENTMON_COMMIT}")
        set(NY_PRESENTMON_ROOT    "${CMAKE_BINARY_DIR}/_deps/presentmon/${NY_PRESENTMON_COMMIT}")

        set(NY_PRESENTDATA_SOURCES
            Debug.cpp GpuTrace.cpp InterPresentActivity.cpp NvidiaTraceConsumer.cpp
            PresentMonTraceConsumer.cpp PresentMonTraceSession.cpp TraceConsumer.cpp TraceLogging.cpp)
        set(NY_PRESENTMON_FILES
            LICENSE.txt
            IntelPresentMon/CommonUtilities/Meta.h
            IntelPresentMon/CommonUtilities/Hash.h
            IntelPresentMon/CommonUtilities/Hash.cpp
            IntelPresentMon/CommonUtilities/SampleStatistics.h
            PresentData/ConsoleAdapter.h
            PresentData/Debug.hpp
            PresentData/GpuTrace.hpp
            PresentData/IFilterBuildListener.h
            PresentData/InterPresentActivity.hpp
            PresentData/NvidiaTraceConsumer.hpp
            PresentData/PresentEventEnums.hpp
            PresentData/PresentMonTraceConsumer.hpp
            PresentData/PresentMonTraceSession.hpp
            PresentData/TraceConsumer.hpp
            PresentData/TraceLogging.h
            PresentData/ETW/Intel_PresentMon.h
            PresentData/ETW/Microsoft_Windows_D3D9.h
            PresentData/ETW/Microsoft_Windows_DXGI.h
            PresentData/ETW/Microsoft_Windows_Direct3D12.h
            PresentData/ETW/Microsoft_Windows_Dwm_Core.h
            PresentData/ETW/Microsoft_Windows_Dwm_Core_Win7.h
            PresentData/ETW/Microsoft_Windows_DxgKrnl.h
            PresentData/ETW/Microsoft_Windows_DxgKrnl_Win7.h
            PresentData/ETW/Microsoft_Windows_EventMetadata.h
            PresentData/ETW/Microsoft_Windows_Kernel_Process.h
            PresentData/ETW/Microsoft_Windows_Win32k.h
            PresentData/ETW/NT_Process.h
            PresentData/ETW/NV_DD.h
            PresentData/ETW/Nvidia_PCL.h
        )
        foreach(_pd_src IN LISTS NY_PRESENTDATA_SOURCES)
            list(APPEND NY_PRESENTMON_FILES "PresentData/${_pd_src}")
        endforeach()

        set(NY_PRESENTMON_OK TRUE)
        foreach(_pm_file IN LISTS NY_PRESENTMON_FILES)
            set(_pm_dst "${NY_PRESENTMON_ROOT}/${_pm_file}")
            if(NOT EXISTS "${_pm_dst}")
                file(DOWNLOAD "${NY_PRESENTMON_URL}/${_pm_file}" "${_pm_dst}.part"
                     STATUS _pm_status TLS_VERIFY ON)
                list(GET _pm_status 0 _pm_code)
                if(NOT _pm_code EQUAL 0)
                    file(REMOVE "${_pm_dst}.part")
                    message(WARNING "[PresentMon] Falha ao baixar ${_pm_file}: ${_pm_status}. "
                                    "FPS/frametime no Windows desativados (use -DNY_ENABLE_PRESENTMON=OFF para nao tentar).")
                    set(NY_PRESENTMON_OK FALSE)
                    break()
                endif()
                file(RENAME "${_pm_dst}.part" "${_pm_dst}")
            endif()
        endforeach()

        if(NY_PRESENTMON_OK)
            # Shims (nossos, GPL-3) no lugar de log/Log.h, Exception.h, PrecisionWaiter.h e win/WinAPI.h.
            set(_pm_shim "${CMAKE_CURRENT_SOURCE_DIR}/windows/frame/presentmon_shim")
            configure_file("${_pm_shim}/log/Log.h"
                           "${NY_PRESENTMON_ROOT}/IntelPresentMon/CommonUtilities/log/Log.h" COPYONLY)
            configure_file("${_pm_shim}/Exception.h"
                           "${NY_PRESENTMON_ROOT}/IntelPresentMon/CommonUtilities/Exception.h" COPYONLY)
            configure_file("${_pm_shim}/PrecisionWaiter.h"
                           "${NY_PRESENTMON_ROOT}/IntelPresentMon/CommonUtilities/PrecisionWaiter.h" COPYONLY)
            configure_file("${_pm_shim}/win/WinAPI.h"
                           "${NY_PRESENTMON_ROOT}/IntelPresentMon/CommonUtilities/win/WinAPI.h" COPYONLY)

            set(_pd_files "")
            foreach(_pd_src IN LISTS NY_PRESENTDATA_SOURCES)
                list(APPEND _pd_files "${NY_PRESENTMON_ROOT}/PresentData/${_pd_src}")
            endforeach()
            add_library(ny_presentdata STATIC ${_pd_files}
                    "${NY_PRESENTMON_ROOT}/IntelPresentMon/CommonUtilities/Hash.cpp"
                    "${_pm_shim}/PresentDataLogSink.cpp")
            target_include_directories(ny_presentdata
                    PRIVATE "${NY_PRESENTMON_ROOT}/IntelPresentMon/CommonUtilities"
                    SYSTEM PUBLIC "${NY_PRESENTMON_ROOT}/PresentData")
            target_compile_definitions(ny_presentdata PRIVATE
                    _WIN32_WINNT=0x0A00 NTDDI_VERSION=0x0A000000 WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE)
            # Código de terceiros: sem avisos do /W4 global
            target_compile_options(ny_presentdata PRIVATE /w /utf-8)
            target_link_libraries(ny_presentdata PUBLIC tdh advapi32)

            target_sources(ny_infrastructure PRIVATE
                    windows/frame/PresentMonFrameBackend.cpp
                    windows/frame/PresentMonFrameBackend.hpp
                    windows/frame/GpuEngineUsageReader.cpp
                    windows/frame/GpuEngineUsageReader.hpp
            )
            target_link_libraries(ny_infrastructure PRIVATE ny_presentdata)
            target_compile_definitions(ny_infrastructure PRIVATE NY_HAS_PRESENTMON=1)
            # Aviso de licença MIT do PresentMon acompanha o binário (bin/<cfg>/licenses/)
            set(NY_PRESENTMON_LICENSE_FILE "${NY_PRESENTMON_ROOT}/LICENSE.txt" PARENT_SCOPE)
            message(STATUS "[PresentMon] PresentData ${NY_PRESENTMON_VERSION} (${NY_PRESENTMON_COMMIT}) "
                           "embutido: FPS/frametime via ETW em processo, sem servico")
        endif()
    endif()

    target_sources(ny_infrastructure PRIVATE
            windows/readers/gpu/DxgiAdapterReader.cpp
            windows/readers/gpu/DxgiAdapterReader.hpp
            windows/readers/gpu/GpuTelemetrySample.hpp
            # ADL: backend padrão de GPU AMD (atiadlxx.dll do driver, carregada em runtime;
            # declarações próprias em AdlApi.hpp, nenhum arquivo do SDK é usado)
            windows/readers/gpu/AdlApi.hpp
            windows/readers/gpu/AdlGpuReader.cpp
            windows/readers/gpu/AdlGpuReader.hpp
    )

    # --------------------------------------------------------
    # ADLX (backend OPCIONAL de GPU AMD; o padrão é a ADL acima)
    # O SDK ADLX (GPUOpen) é distribuído sob licença proprietária da AMD,
    # incompatível com a distribuição GPL-3 deste projeto. Por isso fica
    # DESLIGADO por padrão; ligá-lo é escolha de quem compila (builds
    # pessoais). Os headers NUNCA são versionados: são baixados no configure
    # para o diretório de build, fixados em um commit. A amdadlx64.dll é
    # carregada em tempo de execução (instalada pelo driver AMD).
    # --------------------------------------------------------
    option(NY_ENABLE_ADLX "Backend opcional ADLX (licenca proprietaria AMD; baixa o SDK no configure)" OFF)

    if(NY_ENABLE_ADLX)
        set(NY_ADLX_COMMIT "32b5a740d42295c5dfe9026b9f52683da0f3af91")
        set(NY_ADLX_URL "https://raw.githubusercontent.com/GPUOpen-LibrariesAndSDKs/ADLX/${NY_ADLX_COMMIT}")
        set(NY_ADLX_DIR "${CMAKE_BINARY_DIR}/_deps/adlx")
        set(NY_ADLX_FILES
            SDK/Include/ADLX.h
            SDK/Include/ADLXDefines.h
            SDK/Include/ADLXStructures.h
            SDK/Include/ADLXVersion.h
            SDK/Include/I3DSettings.h
            SDK/Include/I3DSettings1.h
            SDK/Include/I3DSettings2.h
            SDK/Include/I3DSettings3.h
            SDK/Include/IApplications.h
            SDK/Include/IChangedEvent.h
            SDK/Include/ICollections.h
            SDK/Include/IDesktops.h
            SDK/Include/IDisplay3DLUT.h
            SDK/Include/IDisplayGamma.h
            SDK/Include/IDisplayGamut.h
            SDK/Include/IDisplaySettings.h
            SDK/Include/IDisplays.h
            SDK/Include/IDisplays1.h
            SDK/Include/IDisplays2.h
            SDK/Include/IDisplays3.h
            SDK/Include/IGPUAutoTuning.h
            SDK/Include/IGPUManualFanTuning.h
            SDK/Include/IGPUManualGFXTuning.h
            SDK/Include/IGPUManualPowerTuning.h
            SDK/Include/IGPUManualVRAMTuning.h
            SDK/Include/IGPUPresetTuning.h
            SDK/Include/IGPUTuning.h
            SDK/Include/IGPUTuning1.h
            SDK/Include/II2C.h
            SDK/Include/ILog.h
            SDK/Include/IMultiMedia.h
            SDK/Include/IPerformanceMonitoring.h
            SDK/Include/IPerformanceMonitoring1.h
            SDK/Include/IPerformanceMonitoring2.h
            SDK/Include/IPerformanceMonitoring3.h
            SDK/Include/IPowerTuning.h
            SDK/Include/IPowerTuning1.h
            SDK/Include/ISmartAccessMemory.h
            SDK/Include/ISystem.h
            SDK/Include/ISystem1.h
            SDK/Include/ISystem2.h
            SDK/Include/ISystem3.h
            SDK/ADLXHelper/Windows/Cpp/ADLXHelper.h
            SDK/ADLXHelper/Windows/Cpp/ADLXHelper.cpp
            SDK/Platform/Windows/WinAPIs.cpp
        )

        set(NY_ADLX_OK TRUE)
        foreach(_adlx_file IN LISTS NY_ADLX_FILES)
            set(_adlx_dst "${NY_ADLX_DIR}/${NY_ADLX_COMMIT}/${_adlx_file}")
            if(NOT EXISTS "${_adlx_dst}")
                file(DOWNLOAD "${NY_ADLX_URL}/${_adlx_file}" "${_adlx_dst}.part"
                     STATUS _adlx_status TLS_VERIFY ON)
                list(GET _adlx_status 0 _adlx_code)
                if(NOT _adlx_code EQUAL 0)
                    file(REMOVE "${_adlx_dst}.part")
                    message(WARNING "[ADLX] Falha ao baixar ${_adlx_file}: ${_adlx_status}. "
                                    "Telemetria AMD desativada (use -DNY_ENABLE_ADLX=OFF para nao tentar).")
                    set(NY_ADLX_OK FALSE)
                    break()
                endif()
                file(RENAME "${_adlx_dst}.part" "${_adlx_dst}")
            endif()
        endforeach()

        if(NY_ADLX_OK)
            set(_adlx_sdk "${NY_ADLX_DIR}/${NY_ADLX_COMMIT}/SDK")

            add_library(ny_adlx_helper STATIC
                    "${_adlx_sdk}/ADLXHelper/Windows/Cpp/ADLXHelper.cpp"
                    "${_adlx_sdk}/Platform/Windows/WinAPIs.cpp"
            )
            target_include_directories(ny_adlx_helper SYSTEM PUBLIC "${_adlx_sdk}")
            # Código de terceiros: sem avisos do /W4 global
            target_compile_options(ny_adlx_helper PRIVATE /w)

            target_sources(ny_infrastructure PRIVATE
                    windows/readers/gpu/AdlxGpuReader.cpp
                    windows/readers/gpu/AdlxGpuReader.hpp
            )
            target_link_libraries(ny_infrastructure PRIVATE ny_adlx_helper)
            target_compile_definitions(ny_infrastructure PRIVATE NY_HAS_ADLX=1)
            message(STATUS "[ADLX] Backend opcional ADLX habilitado (SDK ${NY_ADLX_COMMIT}); "
                           "nao redistribua binarios GPL-3 com ADLX")
        endif()
    endif()

endif()

# ============================================================
# MACOS (PREPARADO PARA FUTURO)
# ============================================================

if(APPLE)

    target_sources(ny_infrastructure PRIVATE
            mac/factory/MacProviderFactory.cpp
            mac/factory/MacProviderFactory.hpp

            mac/providers/MacCPUProvider.cpp
            mac/providers/MacCPUProvider.hpp
            mac/providers/MacGPUProvider.cpp
            mac/providers/MacGPUProvider.hpp
            mac/providers/MacMemoryProvider.cpp
            mac/providers/MacMemoryProvider.hpp

            mac/sensors/cpu/MacCpuInfoSensor.cpp
            mac/sensors/cpu/MacCpuInfoSensor.hpp
            mac/sensors/cpu/MacCpuUsageSensor.cpp
            mac/sensors/cpu/MacCpuUsageSensor.hpp
            mac/sensors/cpu/MacCpuFrequencySensor.cpp
            mac/sensors/cpu/MacCpuFrequencySensor.hpp
            mac/sensors/cpu/MacCpuTemperatureSensor.cpp
            mac/sensors/cpu/MacCpuTemperatureSensor.hpp
            mac/sensors/ram/MacMemorySensor.cpp
            mac/sensors/ram/MacMemorySensor.hpp

            mac/readers/MacSystemReader.cpp
            mac/readers/MacSystemReader.hpp
            mac/readers/MacCpuInfoReader.cpp
            mac/readers/MacCpuInfoReader.hpp

            mac/smc/MacSmcClient.cpp
            mac/smc/MacSmcClient.hpp
    )

    enable_language(OBJCXX)
    set_source_files_properties(
            mac/frame/MacFrameMetricsBackend.mm
            mac/app/MacAppClassification.mm
        PROPERTIES
            COMPILE_FLAGS "-fobjc-arc")

    target_sources(ny_infrastructure PRIVATE
            mac/frame/MacFrameMetricsBackend.hpp
            mac/frame/MacFrameMetricsBackend.mm
            mac/app/MacAppClassification.hpp
            mac/app/MacAppClassification.mm
    )

    target_link_libraries(ny_infrastructure
        PUBLIC
            "-framework IOKit"
            "-framework CoreFoundation"
            "-framework CoreGraphics"
            "-framework CoreMedia"
            "-framework AppKit"
            "-framework ScreenCaptureKit"
    )

endif()

# ============================================================
# INCLUDE DIRECTORIES
# ============================================================

# Headers compartilhados (shared.h, ny/log/Logger.hpp) ficam em src/include/
set(SHARED_INCLUDE_DIR "${PROJECT_SOURCE_DIR}/src/include")

target_include_directories(ny_infrastructure
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}   # mantém includes relativos ao src
        ${SHARED_INCLUDE_DIR}         # <-- adiciona include/shared.h aqui
)


# ============================================================
# LINK COM DOMAIN
# ============================================================

target_link_libraries(ny_infrastructure
        PUBLIC
        ny_domain
)
