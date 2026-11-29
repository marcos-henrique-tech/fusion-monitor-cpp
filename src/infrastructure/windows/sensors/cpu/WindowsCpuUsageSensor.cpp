// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * NyFusion Monitor
 * Copyright (C) 2026 Nyfari
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Header File Name: WindowsCpuUsageSensor.hpp
 * Source File Name: WindowsCpuUsageSensor.cpp
 * Created by
 * @author Marcos Henrique
 * @date 12/02/2026
 */
#include "WindowsCpuUsageSensor.hpp"
#include "windows/readers/cpu/SystemTimesReader.hpp"
#include "windows/readers/cpu/LogicalProcessorReader.hpp"

#include <algorithm>

namespace ny::infra::windows::sensor {

    namespace {
        double busyPercent(std::uint64_t deltaIdle, std::uint64_t deltaTotal) {
            if (deltaTotal == 0 || deltaIdle > deltaTotal) {
                return 0.0;
            }
            const double usage = (static_cast<double>(deltaTotal - deltaIdle) /
                                  static_cast<double>(deltaTotal)) * 100.0;
            return std::clamp(usage, 0.0, 100.0);
        }
    } // namespace

    void WindowsCpuUsageSensor::update()
    {
        if (updatePerProcessor()) {
            return;
        }
        updateFromSystemTimes();
    }

    /**
     * Uso real por processador lógico (equivalente a /proc/stat por CPU).
     * O total é calculado a partir da soma de todos os processadores.
     */
    bool WindowsCpuUsageSensor::updatePerProcessor()
    {
        reader::ProcessorTimesReader timesReader;
        const auto samplesOpt = timesReader.read();
        if (!samplesOpt.has_value() || samplesOpt->empty()) {
            return false;
        }

        const auto& samples = samplesOpt.value();

        if (m_previousPerCpu.size() != samples.size()) {
            // Primeira amostra (ou mudança de topologia): só armazena.
            m_previousPerCpu = samples;
            m_perThreadUsage.assign(samples.size(), 0.0);
            m_totalUsage = 0.0;
            return true;
        }

        std::uint64_t sumIdle = 0;
        std::uint64_t sumTotal = 0;
        m_perThreadUsage.resize(samples.size());

        for (std::size_t i = 0; i < samples.size(); ++i) {
            const std::uint64_t deltaIdle = samples[i].idle - m_previousPerCpu[i].idle;
            const std::uint64_t deltaTotal = samples[i].total - m_previousPerCpu[i].total;

            m_perThreadUsage[i] = busyPercent(deltaIdle, deltaTotal);
            sumIdle += deltaIdle;
            sumTotal += deltaTotal;
        }

        m_totalUsage = busyPercent(sumIdle, sumTotal);
        m_previousPerCpu = samples;
        return true;
    }

    /**
     * Fallback: GetSystemTimes (apenas uso total; replica nos threads).
     */
    void WindowsCpuUsageSensor::updateFromSystemTimes()
    {
        reader::SystemTimesReader timesReader;
        reader::LogicalProcessorReader topologyReader;

        const auto sample = timesReader.read();
        const auto topoOpt = topologyReader.readCoreAndThreadCount();

        if (!topoOpt.has_value()) {
            m_totalUsage = 0.0;
            m_perThreadUsage.clear();
            return;
        }

        const auto [coreCount, threadCount] = topoOpt.value();
        (void)coreCount;

        const std::uint64_t idle = sample.idle;
        const std::uint64_t total = sample.total;

        if (!m_initialized) {
            m_previousIdle = idle;
            m_previousTotal = total;
            m_totalUsage = 0.0;
            m_perThreadUsage.assign(threadCount, 0.0);
            m_initialized = true;
            return;
        }

        m_totalUsage = busyPercent(idle - m_previousIdle, total - m_previousTotal);

        m_previousIdle = idle;
        m_previousTotal = total;

        m_perThreadUsage.assign(threadCount, m_totalUsage);
    }

    double WindowsCpuUsageSensor::readTotalUsagePercent() const
    {
        return m_totalUsage;
    }

    std::vector<double> WindowsCpuUsageSensor::readPerThreadUsagePercent() const
    {
        return m_perThreadUsage;
    }

}
