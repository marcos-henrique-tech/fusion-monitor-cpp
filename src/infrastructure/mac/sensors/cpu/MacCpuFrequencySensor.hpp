// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <string>
#include <vector>
#include "common/cpu/ICpuFrequencySensor.hpp"

namespace ny::infra::mac::sensor {

    /// Frequência efetiva no macOS.
    /// O sysctl `hw.cpufrequency` é só o valor nominal; o rácio atual do XCPM
    /// não é exposto em userspace (IOReport das P-states exige privilégio).
    /// Medimos um laço curto de somas dependentes (1 ciclo/iteração no Intel)
    /// e rotulamos a fonte. O resultado é limitado pelos rácios min/max do XCPM.
    class MacCpuFrequencySensor final : public ny::infra::common::ICpuFrequencySensor {
    public:
        void update() override;
        double readAverageFrequencyMHz() const override;
        std::vector<double> readPerThreadFrequencyMHz() const override;
        [[nodiscard]] const std::string& source() const { return m_source; }

    private:
        double estimateEffectiveMhz() const;

        double m_mhz{0.0};
        double m_nominalMhz{0.0};
        int m_threads{0};
        std::string m_source;
        int m_minMhz{800};
        int m_maxMhz{3100};
    };

} // namespace ny::infra::mac::sensor
