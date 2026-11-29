// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * NyFusion Monitor
 * Copyright (C) 2026 Nyfari
 * SPDX-License-Identifier: GPL-3.0-or-later
 * @file AdlxGpuReader.hpp
 * @author Marcos Henrique
 * @date 29/11/2026
 *
 * @brief Telemetria de GPUs AMD via ADLX (AMD Device Library eXtra).
 *
 * A biblioteca amdadlx64.dll (instalada pelo driver AMD Adrenalin) é
 * carregada dinamicamente pelo ADLXHelper; se não existir (GPU não AMD
 * ou driver antigo) o reader apenas fica indisponível.
 * Compilado somente quando NY_HAS_ADLX está definido (ver CMake).
 */
#pragma once
#ifndef NY_FUSION_MONITOR_ADLXGPUREADER_HPP
#define NY_FUSION_MONITOR_ADLXGPUREADER_HPP

#include <cstdint>
#include <memory>
#include <optional>
#include <string>

namespace ny::infra::windows::reader {

    struct AdlxGpuSample {
        std::string name;
        std::uint32_t totalVramMB{ 0 };

        std::optional<double> usagePercent;
        std::optional<int> clockMHz;
        std::optional<double> temperatureCelsius;
        std::optional<double> hotspotTemperatureCelsius;
        std::optional<double> powerWatts;          ///< Total Board Power (ou GPU power)
        std::optional<int> fanRpm;
        std::optional<int> vramUsedMB;
        std::optional<int> voltageMilliVolts;
    };

    class AdlxGpuReader final {
    public:
        AdlxGpuReader();
        ~AdlxGpuReader();

        AdlxGpuReader(const AdlxGpuReader&) = delete;
        AdlxGpuReader& operator=(const AdlxGpuReader&) = delete;

        [[nodiscard]] bool isAvailable() const noexcept;
        [[nodiscard]] std::optional<AdlxGpuSample> read();

    private:
        struct Impl;
        std::unique_ptr<Impl> m_impl;
    };

} // namespace ny::infra::windows::reader

#endif // NY_FUSION_MONITOR_ADLXGPUREADER_HPP
