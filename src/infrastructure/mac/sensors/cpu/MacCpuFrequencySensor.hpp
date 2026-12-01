// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
/**
 * @file MacCpuFrequencySensor.hpp
 * @brief Frequência efetiva no macOS: estimativa por laço em x86_64 (só com
 *        consumidor ativo e intervalo mínimo) ou sysctl nominal.
 */
#include "common/cpu/ICpuFrequencySensor.hpp"

#include <chrono>
#include <string>
#include <vector>

namespace ny::infra::mac::sensor {

    class MacCpuFrequencySensor final : public ny::infra::common::ICpuFrequencySensor {
    public:
        void update() override;
        [[nodiscard]] double readAverageFrequencyMHz() const override;
        [[nodiscard]] std::vector<double> readPerThreadFrequencyMHz() const override;

        [[nodiscard]] const std::string& source() const { return m_source; }

        /// Janela visível ou cliente mobile autenticado. A estimativa cara só
        /// corre com pelo menos um consumidor.
        static void addLiveConsumer();
        static void removeLiveConsumer();
        [[nodiscard]] static int liveConsumerCount();

    private:
        double estimateEffectiveMhz() const;

        double m_mhz{0.0};
        double m_nominalMhz{0.0};
        int m_threads{0};
        int m_minMhz{800};
        int m_maxMhz{0};
        std::string m_source{"sysctl hw.cpufrequency (nominal)"};
        std::chrono::steady_clock::time_point m_lastEstimate{};
    };

} // namespace ny::infra::mac::sensor
