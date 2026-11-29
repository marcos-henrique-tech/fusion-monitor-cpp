// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * @file GpuTelemetrySample.hpp
 * @author Marcos Henrique
 * @date 29/11/2026
 *
 * @brief Amostra de telemetria de GPU comum aos backends do Windows (ADL, ADLX).
 */
#pragma once
#ifndef NY_FUSION_MONITOR_GPUTELEMETRYSAMPLE_HPP
#define NY_FUSION_MONITOR_GPUTELEMETRYSAMPLE_HPP

#include <cstdint>
#include <optional>
#include <string>

namespace ny::infra::windows::reader {

    struct GpuTelemetrySample {
        std::string name;
        std::uint32_t totalVramMB{ 0 };

        std::optional<double> usagePercent;
        std::optional<int> clockMHz;
        std::optional<double> temperatureCelsius;          ///< edge
        std::optional<double> hotspotTemperatureCelsius;   ///< junction / hotspot
        std::optional<double> powerWatts;                  ///< board power (RDNA3+) ou ASIC power
        std::optional<int> fanRpm;
        std::optional<int> vramUsedMB;
        std::optional<int> voltageMilliVolts;

        /// Preenche os campos ausentes com os de outra amostra.
        void fillMissingFrom(const GpuTelemetrySample& other) {
            if (name.empty()) name = other.name;
            if (totalVramMB == 0) totalVramMB = other.totalVramMB;
            if (!usagePercent) usagePercent = other.usagePercent;
            if (!clockMHz) clockMHz = other.clockMHz;
            if (!temperatureCelsius) temperatureCelsius = other.temperatureCelsius;
            if (!hotspotTemperatureCelsius) hotspotTemperatureCelsius = other.hotspotTemperatureCelsius;
            if (!powerWatts) powerWatts = other.powerWatts;
            if (!fanRpm) fanRpm = other.fanRpm;
            if (!vramUsedMB) vramUsedMB = other.vramUsedMB;
            if (!voltageMilliVolts) voltageMilliVolts = other.voltageMilliVolts;
        }

        /// true quando todas as métricas ao vivo foram obtidas.
        [[nodiscard]] bool isComplete() const noexcept {
            return usagePercent && clockMHz && temperatureCelsius && hotspotTemperatureCelsius
                && powerWatts && fanRpm && vramUsedMB && voltageMilliVolts && totalVramMB > 0;
        }
    };

} // namespace ny::infra::windows::reader

#endif // NY_FUSION_MONITOR_GPUTELEMETRYSAMPLE_HPP
