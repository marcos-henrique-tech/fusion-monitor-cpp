// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
#include <vector>
#include "common/cpu/ICpuUsageSensor.hpp"

namespace ny::infra::mac::sensor {

    class MacCpuUsageSensor final : public ny::infra::common::ICpuUsageSensor {
    public:
        void update() override;
        double readTotalUsagePercent() const override;
        std::vector<double> readPerThreadUsagePercent() const override;

    private:
        struct Ticks {
            std::uint64_t user{0};
            std::uint64_t system{0};
            std::uint64_t idle{0};
            std::uint64_t nice{0};
            std::uint64_t total() const { return user + system + idle + nice; }
            std::uint64_t idleAll() const { return idle; }
        };

        static double usageOf(const Ticks& a, const Ticks& b);

        bool m_hasPrevious{false};
        Ticks m_prevTotal{};
        Ticks m_currTotal{};
        std::vector<Ticks> m_prevPer{};
        std::vector<Ticks> m_currPer{};
    };

} // namespace ny::infra::mac::sensor
