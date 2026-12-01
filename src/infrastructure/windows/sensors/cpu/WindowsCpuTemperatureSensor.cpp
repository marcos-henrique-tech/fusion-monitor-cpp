// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * NyFusion Monitor
 * Copyright (C) 2026 Nyfari
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Header File Name: WindowsCpuTemperatureSensor.hpp
 * Source File Name: WindowsCpuTemperatureSensor.cpp
 * Created by
 * @author Marcos Henrique
 * @date 12/02/2026
 */
#include "WindowsCpuTemperatureSensor.hpp"
#include "ny/log/Logger.hpp"
#include "windows/lowlevel/CpuLowLevelService.hpp"
#include "windows/readers/cpu/PdhThermalZoneReader.hpp"
#include "windows/readers/cpu/WmiTemperatureReader.hpp"
#include "windows/readers/cpu/LogicalProcessorReader.hpp"

#include <numeric>
#include <optional>

namespace ny::infra::windows::sensor {

    using ny::log::Logger;
    using namespace ny::infra::windows::reader;

    namespace {
        // A zona térmica ACPI quase nunca existe em desktops; não insistir a cada ciclo.
        constexpr auto kWmiRetryInterval = std::chrono::seconds(60);
    }

    WindowsCpuTemperatureSensor::WindowsCpuTemperatureSensor()
        : m_service(std::make_shared<ny::infra::windows::lowlevel::CpuLowLevelService>())
        , m_ownsService(true) {
    }

    WindowsCpuTemperatureSensor::WindowsCpuTemperatureSensor(
        std::shared_ptr<ny::infra::windows::lowlevel::CpuLowLevelService> service)
        : m_service(std::move(service))
        , m_ownsService(false) {
    }

    WindowsCpuTemperatureSensor::~WindowsCpuTemperatureSensor() = default;

    void WindowsCpuTemperatureSensor::update() {

        if (m_coreCount <= 0) {
            LogicalProcessorReader topoReader;
            if (auto topo = topoReader.readCoreAndThreadCount(); topo.has_value()) {
                m_coreCount = topo->first;
            }
        }

        // ============================================================
        // 1) Backends de baixo nível (ThermGuard -> PawnIO -> LHM)
        // ============================================================

        if (m_service) {
            if (m_ownsService) {
                m_service->update();
            }
            const auto sample = m_service->sample();
            if (sample.hasTemperature()) {
                const auto& cores = sample.coreTemperaturesCelsius;
                if (sample.packageTemperatureCelsius.has_value()) {
                    m_averageTemperature = *sample.packageTemperatureCelsius;
                } else {
                    m_averageTemperature = std::accumulate(cores.begin(), cores.end(), 0.0)
                        / static_cast<double>(cores.size());
                }
                if (!cores.empty()) {
                    m_perCoreTemperatures = cores;
                } else {
                    m_perCoreTemperatures.assign(m_coreCount > 0 ? m_coreCount : 1, m_averageTemperature);
                }
                m_source = m_service->source();
                return;
            }
        }

        // ============================================================
        // 2) PDH zona térmica ACPI (sem driver, sem elevação)
        // ============================================================

        if (!m_pdhThermal) {
            m_pdhThermal = std::make_unique<PdhThermalZoneReader>();
        }
        if (m_pdhThermal->available()) {
            if (auto pdh = m_pdhThermal->read(); pdh.has_value()) {
                m_averageTemperature = pdh->celsius;
                m_perCoreTemperatures.assign(m_coreCount > 0 ? m_coreCount : 1, pdh->celsius);
                m_source = "acpi-thermal-zone";
                return;
            }
        }

        // ============================================================
        // 3) WMI (MSAcpi e Win32_Perf zona térmica)
        // ============================================================

        const auto now = std::chrono::steady_clock::now();
        if (now >= m_nextWmiAttempt) {
            WmiTemperatureReader wmi;
            if (auto wmiTemp = wmi.readTemperatureCelsius(); wmiTemp.has_value()) {
                m_averageTemperature = *wmiTemp;
                m_perCoreTemperatures.assign(m_coreCount > 0 ? m_coreCount : 1, *wmiTemp);
                m_source = "acpi-thermal-zone";
                return;
            }
            m_nextWmiAttempt = now + kWmiRetryInterval;
            Logger::log(ny::log::Level::Debug, "WindowsCpuTemperatureSensor",
                "Nenhuma fonte de temperatura disponível (sem driver/LHM e sem zona térmica ACPI)");
        }

        // ============================================================
        // 3) Sem fonte
        // ============================================================

        m_averageTemperature = 0.0;
        m_perCoreTemperatures.clear();
        m_source.clear();
    }

    double WindowsCpuTemperatureSensor::readAverageTemperatureCelsius() const {
        return m_averageTemperature;
    }

    std::vector<double> WindowsCpuTemperatureSensor::readPerCoreTemperatureCelsius() const {
        return m_perCoreTemperatures;
    }

    std::string WindowsCpuTemperatureSensor::source() const {
        return m_source;
    }

} // namespace ny::infra::windows::sensor
