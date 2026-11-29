// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * NyFusion Monitor
 * Copyright (C) 2026 Nyfari
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Header File Name: WindowsGPUProvider.hpp
 * Source File Name: WindowsGPUProvider.cpp
 * Created by
 * @author Marcos Henrique
 * @date 12/02/2026
 */
#include "WindowsGpuProvider.hpp"

#if defined(NY_HAS_ADLX)
#include "windows/readers/gpu/AdlxGpuReader.hpp"
#endif

namespace ny::infra::windows {

    namespace {
        constexpr std::uint32_t kAmdVendorId = 0x1002;
        constexpr std::uint64_t kMiB = 1024ull * 1024ull;
        constexpr std::uint64_t kGiB = 1024ull * kMiB;

        void setVramTotal(ny::domain::hardware::GPUInfo& info, std::uint64_t bytes) {
            info.vramTotalBytes = bytes;
            info.vramTotalMB = static_cast<std::uint32_t>(bytes / kMiB);
            info.vramTotalGB = static_cast<std::uint32_t>((bytes + kGiB / 2) / kGiB);
        }
    } // namespace

    WindowsGPUProvider::WindowsGPUProvider() {
#if defined(NY_HAS_ADLX)
        auto adlx = std::make_unique<reader::AdlxGpuReader>();
        if (adlx->isAvailable()) {
            m_adlx = std::move(adlx);
        }
#endif
        reader::DxgiAdapterReader dxgi;
        m_adapter = dxgi.readPrimaryAdapter(m_adlx ? kAmdVendorId : 0);
    }

    WindowsGPUProvider::~WindowsGPUProvider() = default;

    ny::domain::hardware::GPUInfo WindowsGPUProvider::collect() {
        using namespace ny::domain::hardware;

        GPUInfo info{};

        if (m_adapter.has_value()) {
            info.vendor = m_adapter->vendor;
            info.model = m_adapter->name;
            info.driverVersion = m_adapter->driverVersion;
            setVramTotal(info, m_adapter->dedicatedVideoMemoryBytes);
        }

#if defined(NY_HAS_ADLX)
        if (m_adlx) {
            if (const auto sample = m_adlx->read(); sample.has_value()) {
                info.vendor = "AMD";
                if (!sample->name.empty()) {
                    info.model = sample->name;
                }
                if (sample->totalVramMB > 0) {
                    setVramTotal(info, static_cast<std::uint64_t>(sample->totalVramMB) * kMiB);
                }

                if (sample->usagePercent)       info.utilizationPercent = static_cast<float>(*sample->usagePercent);
                if (sample->clockMHz && *sample->clockMHz >= 0)
                                                info.frequencyMHz = static_cast<std::uint32_t>(*sample->clockMHz);
                if (sample->temperatureCelsius) info.temperatureCelsius = static_cast<float>(*sample->temperatureCelsius);
                if (sample->hotspotTemperatureCelsius)
                                                info.hotspotTemperatureCelsius = static_cast<float>(*sample->hotspotTemperatureCelsius);
                if (sample->powerWatts)         info.powerWatts = static_cast<float>(*sample->powerWatts);
                if (sample->fanRpm && *sample->fanRpm >= 0)
                                                info.fanRpm = static_cast<std::uint32_t>(*sample->fanRpm);
                if (sample->voltageMilliVolts && *sample->voltageMilliVolts >= 0)
                                                info.coreVoltageMilliVolts = static_cast<std::uint32_t>(*sample->voltageMilliVolts);
                if (sample->vramUsedMB && *sample->vramUsedMB >= 0) {
                    const auto usedMB = static_cast<std::uint64_t>(*sample->vramUsedMB);
                    info.vramUsedMB = usedMB;
                    info.vramUsedGB = usedMB / 1024u;
                }
            }
        }
#endif

        return info;
    }

} // namespace ny::infra::windows
