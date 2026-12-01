#pragma once
/**
 * @file MetricsHub.hpp
 * @author Marcos Henrique
 * @date 29/11/2026
 * @brief Agrega hardware (HardwareMonitorService) + métricas de frame em um
 *        MetricsSnapshot único e o entrega aos IMetricsPublisher registrados.
 *
 * - Thread-safe: updateHardware() roda na thread de coleta, updateFrameMetrics()
 *   na thread da UI/serviço de frame.
 * - Cadência: publica a cada updateHardware() (≈1 Hz); updateFrameMetrics() só
 *   atualiza o estado, que segue no próximo snapshot.
 * - latest() serve para pull (ex.: endpoint "GET /snapshot" futuro).
 */
#ifndef NY_FUSION_MONITOR_METRICSHUB_HPP
#define NY_FUSION_MONITOR_METRICSHUB_HPP

#include <memory>
#include <mutex>
#include <vector>

#include "metrics/IMetricsPublisher.hpp"
#include "metrics/MetricsSnapshot.hpp"

namespace ny::application::services {

class MetricsHub final {
public:
    void updateHardware(const ny::domain::hardware::CPUInfo& cpu,
                        const ny::domain::hardware::GPUInfo& gpu,
                        const ny::domain::hardware::MemoryInfo& memory);
    void updateFrameMetrics(const ny::domain::frame::FrameMetricsInfo& frame);

    [[nodiscard]] ny::domain::metrics::MetricsSnapshot latest() const;

    void addPublisher(std::shared_ptr<ny::domain::metrics::IMetricsPublisher> publisher);
    void removePublisher(const ny::domain::metrics::IMetricsPublisher* publisher);

private:
    mutable std::mutex m_mutex;
    ny::domain::metrics::MetricsSnapshot m_latest{};
    std::vector<std::shared_ptr<ny::domain::metrics::IMetricsPublisher>> m_publishers;
};

} // namespace ny::application::services

#endif // NY_FUSION_MONITOR_METRICSHUB_HPP
