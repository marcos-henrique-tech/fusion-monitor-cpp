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
        common/gpu/IGpuDriverSensor.hpp
        common/gpu/IGpuFeatureSensor.hpp
        common/gpu/IGpuFrequencySensor.hpp
        common/gpu/IGpuMemorySensor.hpp
        common/gpu/IGpuPowerSensor.hpp
        common/gpu/IGpuTemperatureSensor.hpp
        common/gpu/IGpuUtilizationSensor.hpp
        common/gpu/IGpuSensor.hpp
        common/IMemorySensor.hpp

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
            ../common/Logger.cpp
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
    )

    # pdh: contadores de desempenho (frequência atual por CPU)
    target_link_libraries(ny_infrastructure PRIVATE pdh)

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
            mac/providers/MacMemoryProvider.cpp
            mac/providers/MacMemoryProvider.hpp

            mac/sensors/cpu/MacCpuUsageSensor.cpp
            mac/sensors/cpu/MacCpuUsageSensor.hpp

            mac/readers/MacSystemReader.cpp
            mac/readers/MacSystemReader.hpp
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