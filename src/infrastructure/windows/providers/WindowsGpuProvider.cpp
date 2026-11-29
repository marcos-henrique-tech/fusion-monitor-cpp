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

#include "windows/readers/gpu/AdlGpuReader.hpp"
#include "windows/readers/gpu/GpuTelemetrySample.hpp"

#if defined(NY_HAS_ADLX)
#include "windows/readers/gpu/AdlxGpuReader.hpp"
#else
namespace ny::infra::windows::reader {
    /// Sem NY_ENABLE_ADLX: tipo vazio só para o unique_ptr (m_adlx fica sempre nulo).
    class AdlxGpuReader final {};
}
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

        void apply(ny::domain::hardware::GPUInfo& info, const reader::GpuTelemetrySample& s) {
            info.vendor = "AMD";
            if (!s.name.empty()) info.model = s.name;
            if (s.totalVramMB > 0) setVramTotal(info, static_cast<std::uint64_t>(s.totalVramMB) * kMiB);

            if (s.usagePercent)              info.utilizationPercent = static_cast<float>(*s.usagePercent);
            if (s.clockMHz && *s.clockMHz >= 0)
                                             info.frequencyMHz = static_cast<std::uint32_t>(*s.clockMHz);
            if (s.temperatureCelsius)        info.temperatureCelsius = static_cast<float>(*s.temperatureCelsius);
            if (s.hotspotTemperatureCelsius) info.hotspotTemperatureCelsius = static_cast<float>(*s.hotspotTemperatureCelsius);
            if (s.powerWatts)                info.powerWatts = static_cast<float>(*s.powerWatts);
            if (s.fanRpm && *s.fanRpm >= 0)  info.fanRpm = static_cast<std::uint32_t>(*s.fanRpm);
            if (s.voltageMilliVolts && *s.voltageMilliVolts >= 0)
                                             info.coreVoltageMilliVolts = static_cast<std::uint32_t>(*s.voltageMilliVolts);
            if (s.vramUsedMB && *s.vramUsedMB >= 0) {
                const auto usedMB = static_cast<std::uint64_t>(*s.vramUsedMB);
                info.vramUsedMB = usedMB;
                info.vramUsedGB = usedMB / 1024u;
            }
        }
    } // namespace

    WindowsGPUProvider::WindowsGPUProvider() {
        auto adl = std::make_unique<reader::AdlGpuReader>();
        if (adl->isAvailable()) {
            m_adl = std::move(adl);
        }
#if defined(NY_HAS_ADLX)
        auto adlx = std::make_unique<reader::AdlxGpuReader>();
        if (adlx->isAvailable()) {
            m_adlx = std::move(adlx);
        }
#endif
        reader::DxgiAdapterReader dxgi;
        m_adapter = dxgi.readPrimaryAdapter((m_adl || m_adlx) ? kAmdVendorId : 0);
    }

    WindowsGPUProvider::~WindowsGPUProvider() = default;

    std::string WindowsGPUProvider::backendStatus() const {
        std::string s = m_adl ? "ADL: " + m_adl->status() : std::string("ADL: indisponível");
#if defined(NY_HAS_ADLX)
        s += m_adlx ? " | ADLX: ativo" : " | ADLX: indisponível";
#else
        s += " | ADLX: não compilado";
#endif
        s += m_adapter ? " | DXGI: " + m_adapter->name : std::string(" | DXGI: sem adaptador");
        return s;
    }

    ny::domain::hardware::GPUInfo WindowsGPUProvider::collect() {
        using namespace ny::domain::hardware;

        GPUInfo info{};

        if (m_adapter.has_value()) {
            info.vendor = m_adapter->vendor;
            info.model = m_adapter->name;
            info.driverVersion = m_adapter->driverVersion;
            setVramTotal(info, m_adapter->dedicatedVideoMemoryBytes);
        }

        std::optional<reader::GpuTelemetrySample> sample;
        if (m_adl) {
            sample = m_adl->read();
        }

#if defined(NY_HAS_ADLX)
        // ADLX só entra se a ADL falhou ou deixou métricas de fora.
        if (m_adlx && (!sample || !sample->isComplete())) {
            if (auto adlxSample = m_adlx->read(); adlxSample.has_value()) {
                if (sample) {
                    sample->fillMissingFrom(*adlxSample);
                } else {
                    sample = std::move(adlxSample);
                }
            }
        }
#endif

        if (sample) {
            apply(info, *sample);
            if (m_adapter.has_value() && !m_adapter->name.empty()) {
                info.model = m_adapter->name; // nome amigável do DXGI ("AMD Radeon RX 6750 XT")
            }
        }

        return info;
    }

} // namespace ny::infra::windows
