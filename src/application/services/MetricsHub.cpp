/**
 * @file MetricsHub.cpp
 * @author Marcos Henrique
 * @date 29/11/2026
 */
#include "services/MetricsHub.hpp"

#include <algorithm>
#include <chrono>

namespace ny::application::services {

namespace {
std::int64_t nowUnixMs()
{
    using namespace std::chrono;
    return duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
}
} // namespace

void MetricsHub::updateHardware(const ny::domain::hardware::CPUInfo& cpu,
                                const ny::domain::hardware::GPUInfo& gpu,
                                const ny::domain::hardware::MemoryInfo& memory)
{
    ny::domain::metrics::MetricsSnapshot snapshot;
    std::vector<std::shared_ptr<ny::domain::metrics::IMetricsPublisher>> publishers;
    {
        std::lock_guard lock(m_mutex);
        m_latest.cpu = cpu;
        m_latest.gpu = gpu;
        m_latest.memory = memory;
        m_latest.hardwareValid = true;
        m_latest.timestampUnixMs = nowUnixMs();
        ++m_latest.sequence;
        snapshot = m_latest;
        publishers = m_publishers;
    }
    for (const auto& p : publishers) {
        try {
            p->publish(snapshot);
        } catch (...) {
            // Um publicador com falha não pode derrubar a coleta.
        }
    }
}

void MetricsHub::updateFrameMetrics(const ny::domain::frame::FrameMetricsInfo& frame)
{
    std::lock_guard lock(m_mutex);
    m_latest.frame = frame;
}

ny::domain::metrics::MetricsSnapshot MetricsHub::latest() const
{
    std::lock_guard lock(m_mutex);
    return m_latest;
}

void MetricsHub::addPublisher(std::shared_ptr<ny::domain::metrics::IMetricsPublisher> publisher)
{
    if (!publisher) return;
    std::lock_guard lock(m_mutex);
    m_publishers.push_back(std::move(publisher));
}

void MetricsHub::removePublisher(const ny::domain::metrics::IMetricsPublisher* publisher)
{
    std::lock_guard lock(m_mutex);
    std::erase_if(m_publishers, [publisher](const auto& p) { return p.get() == publisher; });
}

} // namespace ny::application::services
