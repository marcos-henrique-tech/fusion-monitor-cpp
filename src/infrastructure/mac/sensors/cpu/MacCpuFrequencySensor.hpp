// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <vector>
#include "common/cpu/ICpuFrequencySensor.hpp"

namespace ny::infra::mac::sensor {

    /// Frequência via sysctl (hw.cpufrequency). No Intel, o valor costuma ser a
    /// frequência nominal; o turbo instantâneo por núcleo não é exposto em userspace.
    class MacCpuFrequencySensor final : public ny::infra::common::ICpuFrequencySensor {
    public:
        void update() override;
        double readAverageFrequencyMHz() const override;
        std::vector<double> readPerThreadFrequencyMHz() const override;

    private:
        double m_mhz{0.0};
        int m_threads{0};
    };

} // namespace ny::infra::mac::sensor
