// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
#include "common/IMemorySensor.hpp"

namespace ny::infra::mac::sensor {

    class MacMemorySensor final : public ny::infra::common::IMemorySensor {
    public:
        void update() override;
        std::uint64_t readTotalMemory() const override { return m_total; }
        std::uint64_t readUsedMemory() const override { return m_used; }
        std::uint64_t readFreeMemory() const override { return m_free; }
        double readUsagePercent() const override { return m_percent; }

    private:
        std::uint64_t m_total{0};
        std::uint64_t m_used{0};
        std::uint64_t m_free{0};
        double m_percent{0.0};
    };

} // namespace ny::infra::mac::sensor
