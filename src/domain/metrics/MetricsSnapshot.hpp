#pragma once
/**
 * @file MetricsSnapshot.hpp
 * @author Marcos Henrique
 * @date 29/11/2026
 * @brief Foto completa e autocontida de todas as métricas (CPU, GPU, memória e
 *        frame) em um instante. É o contrato para consumidores fora da UI
 *        (modo em segundo plano, cliente mobile futuro).
 */
#ifndef NY_FUSION_MONITOR_METRICSSNAPSHOT_HPP
#define NY_FUSION_MONITOR_METRICSSNAPSHOT_HPP

#include <cstdint>

#include "frame/FrameMetricsInfo.hpp"
#include "hardware/CPUInfo.hpp"
#include "hardware/GPUInfo.hpp"
#include "hardware/MemoryInfo.hpp"

namespace ny::domain::metrics {

struct MetricsSnapshot {
    static constexpr int kSchemaVersion = 1;

    std::uint64_t sequence{0};          ///< incrementa a cada publicação
    std::int64_t  timestampUnixMs{0};   ///< UTC, milissegundos desde a época Unix

    bool hardwareValid{false};          ///< false até a primeira coleta de hardware
    ny::domain::hardware::CPUInfo    cpu{};
    ny::domain::hardware::GPUInfo    gpu{};
    ny::domain::hardware::MemoryInfo memory{};

    ny::domain::frame::FrameMetricsInfo frame{};
};

} // namespace ny::domain::metrics

#endif // NY_FUSION_MONITOR_METRICSSNAPSHOT_HPP
