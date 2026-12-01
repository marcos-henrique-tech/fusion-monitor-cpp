// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
#include "MacProviderFactory.hpp"

#include "mac/providers/MacCPUProvider.hpp"
#include "mac/providers/MacGPUProvider.hpp"
#include "mac/providers/MacMemoryProvider.hpp"
#include "mac/sensors/cpu/MacCpuFrequencySensor.hpp"
#include "mac/sensors/cpu/MacCpuInfoSensor.hpp"
#include "mac/sensors/cpu/MacCpuTemperatureSensor.hpp"
#include "mac/sensors/cpu/MacCpuUsageSensor.hpp"
#include "mac/sensors/ram/MacMemorySensor.hpp"
#include "mac/smc/MacSmcClient.hpp"

#include <memory>

namespace ny::infra::mac {

    std::unique_ptr<ny::domain::providers::CPUProvider>
    MacProviderFactory::createCpuProvider() const {
        auto smc = std::make_shared<ny::infra::mac::smc::MacSmcClient>();
        return std::make_unique<MacCPUProvider>(
            std::make_unique<ny::infra::mac::sensor::MacCpuInfoSensor>(),
            std::make_unique<ny::infra::mac::sensor::MacCpuFrequencySensor>(),
            std::make_unique<ny::infra::mac::sensor::MacCpuUsageSensor>(),
            std::make_unique<ny::infra::mac::sensor::MacCpuTemperatureSensor>(std::move(smc)));
    }

    std::unique_ptr<ny::domain::providers::MemoryProvider>
    MacProviderFactory::createMemoryProvider() const {
        return std::make_unique<MacMemoryProvider>(
            std::make_unique<ny::infra::mac::sensor::MacMemorySensor>());
    }

    std::unique_ptr<ny::domain::providers::GPUProvider>
    MacProviderFactory::createGpuProvider() const {
        auto smc = std::make_shared<ny::infra::mac::smc::MacSmcClient>();
        return std::make_unique<MacGPUProvider>(std::move(smc));
    }

} // namespace ny::infra::mac
