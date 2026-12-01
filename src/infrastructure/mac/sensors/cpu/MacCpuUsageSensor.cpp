// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
#include "MacCpuUsageSensor.hpp"

#include <mach/mach.h>
#include <mach/mach_host.h>
#include <mach/processor_info.h>

#include <algorithm>

namespace ny::infra::mac::sensor {

    double MacCpuUsageSensor::usageOf(const Ticks& a, const Ticks& b) {
        const auto totalDelta = static_cast<double>(b.total() - a.total());
        const auto idleDelta = static_cast<double>(b.idleAll() - a.idleAll());
        if (totalDelta <= 0.0) {
            return 0.0;
        }
        return std::clamp(100.0 * (1.0 - idleDelta / totalDelta), 0.0, 100.0);
    }

    void MacCpuUsageSensor::update() {
        natural_t cpuCount = 0;
        processor_info_array_t infoArray = nullptr;
        mach_msg_type_number_t infoCount = 0;
        const kern_return_t kr = host_processor_info(
            mach_host_self(), PROCESSOR_CPU_LOAD_INFO, &cpuCount, &infoArray, &infoCount);
        if (kr != KERN_SUCCESS || !infoArray || cpuCount == 0) {
            if (infoArray) {
                vm_deallocate(mach_task_self(), reinterpret_cast<vm_address_t>(infoArray),
                              static_cast<vm_size_t>(infoCount) * sizeof(integer_t));
            }
            return;
        }

        auto* load = reinterpret_cast<processor_cpu_load_info_t>(infoArray);
        std::vector<Ticks> per(cpuCount);
        Ticks total{};
        for (natural_t i = 0; i < cpuCount; ++i) {
            Ticks t;
            t.user = load[i].cpu_ticks[CPU_STATE_USER];
            t.system = load[i].cpu_ticks[CPU_STATE_SYSTEM];
            t.idle = load[i].cpu_ticks[CPU_STATE_IDLE];
            t.nice = load[i].cpu_ticks[CPU_STATE_NICE];
            per[i] = t;
            total.user += t.user;
            total.system += t.system;
            total.idle += t.idle;
            total.nice += t.nice;
        }
        vm_deallocate(mach_task_self(), reinterpret_cast<vm_address_t>(infoArray),
                      static_cast<vm_size_t>(infoCount) * sizeof(integer_t));

        if (m_hasPrevious) {
            m_prevTotal = m_currTotal;
            m_prevPer = m_currPer;
        }
        m_currTotal = total;
        m_currPer = std::move(per);
        if (!m_hasPrevious) {
            m_prevTotal = m_currTotal;
            m_prevPer = m_currPer;
            m_hasPrevious = true;
        }
    }

    double MacCpuUsageSensor::readTotalUsagePercent() const {
        if (!m_hasPrevious) {
            return 0.0;
        }
        return usageOf(m_prevTotal, m_currTotal);
    }

    std::vector<double> MacCpuUsageSensor::readPerThreadUsagePercent() const {
        std::vector<double> out;
        if (!m_hasPrevious) {
            return out;
        }
        const auto n = std::min(m_prevPer.size(), m_currPer.size());
        out.reserve(n);
        for (std::size_t i = 0; i < n; ++i) {
            out.push_back(usageOf(m_prevPer[i], m_currPer[i]));
        }
        return out;
    }

} // namespace ny::infra::mac::sensor
