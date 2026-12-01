// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include "common/cpu/ICpuTemperatureSensor.hpp"
#include "hardware/CPUInfo.hpp"
#include "mac/smc/MacSmcClient.hpp"

namespace ny::infra::mac::sensor {

    class MacCpuTemperatureSensor final : public ny::infra::common::ICpuTemperatureSensor {
    public:
        explicit MacCpuTemperatureSensor(std::shared_ptr<ny::infra::mac::smc::MacSmcClient> smc);

        void update() override;
        double readAverageTemperatureCelsius() const override;
        std::vector<double> readPerCoreTemperatureCelsius() const override;
        [[nodiscard]] std::string source() const override;

        [[nodiscard]] const std::vector<ny::domain::hardware::FanReading>& fans() const { return m_fans; }
        [[nodiscard]] std::optional<double> packagePowerWatts() const { return m_packagePower; }

    private:
        std::shared_ptr<ny::infra::mac::smc::MacSmcClient> m_smc;
        double m_average{0.0};
        std::vector<double> m_cores;
        std::vector<ny::domain::hardware::FanReading> m_fans;
        std::optional<double> m_packagePower;
        std::string m_source;
    };

} // namespace ny::infra::mac::sensor
