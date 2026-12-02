/**
 * @file HardwareBackendService.cpp
 * @author Marcos Henrique
 * @date 03/04/2026
 */

#include "HardwareBackendService.hpp"

#include <exception>

#include "publishers/JsonFileMetricsPublisher.hpp"

#if defined(__linux__)
#include "linux/factory/LinuxProviderFactory.hpp"
using PlatformProviderFactory = ny::infra::linux::LinuxProviderFactory;
#elif defined(_WIN32)
#include "windows/factory/WindowsProviderFactory.hpp"
using PlatformProviderFactory = ny::infra::windows::WindowsProviderFactory;
#elif defined(__APPLE__)
#include "mac/factory/MacProviderFactory.hpp"
using PlatformProviderFactory = ny::infra::mac::MacProviderFactory;
#else
#error Unsupported platform
#endif

namespace ny::ui::services {

    HardwareBackendService::HardwareBackendService()
        : m_metricsHub(std::make_shared<ny::application::services::MetricsHub>()) {
        // Diagnóstico opcional: NY_METRICS_DUMP=<arquivo.json> grava o snapshot a cada coleta.
        if (auto dump = ny::application::publishers::JsonFileMetricsPublisher::fromEnvironment()) {
            m_metricsHub->addPublisher(std::move(dump));
        }
        PlatformProviderFactory providerFactory;
        m_cpuProvider = providerFactory.createCpuProvider();
        m_memoryProvider = providerFactory.createMemoryProvider();
        m_gpuProvider = providerFactory.createGpuProvider();

        m_monitorService = std::make_unique<ny::application::services::HardwareMonitorService>(
            *m_cpuProvider,
            *m_memoryProvider,
            *m_gpuProvider
        );
    }

    std::optional<HardwareBackendService::DashboardSnapshot> HardwareBackendService::readSnapshot() {
        try {
            const auto snapshot = m_monitorService->collectSnapshot();
            m_lastError.clear();
            m_metricsHub->updateHardware(snapshot.cpu, snapshot.gpu, snapshot.memory);
            return DashboardSnapshot{snapshot.cpu, snapshot.gpu, snapshot.memory};
        } catch (const std::exception& ex) {
            m_lastError = ex.what();
            return std::nullopt;
        } catch (...) {
            m_lastError = "Falha desconhecida ao coletar hardware";
            return std::nullopt;
        }
    }

    const std::string& HardwareBackendService::lastError() const {
        return m_lastError;
    }

    std::shared_ptr<ny::application::services::MetricsHub> HardwareBackendService::metricsHub() const {
        return m_metricsHub;
    }

} // namespace ny::ui::services
