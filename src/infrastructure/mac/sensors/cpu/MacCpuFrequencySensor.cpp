// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
#include "MacCpuFrequencySensor.hpp"
#include "mac/readers/MacSystemReader.hpp"

namespace ny::infra::mac::sensor {

    void MacCpuFrequencySensor::update() {
        using ny::infra::mac::reader::readSysctlInt;
        using ny::infra::mac::reader::readSysctlU64;
        const auto hz = readSysctlU64("hw.cpufrequency");
        m_mhz = (hz > 0) ? (static_cast<double>(hz) / 1'000'000.0) : 0.0;
        m_threads = readSysctlInt("hw.logicalcpu");
        if (m_threads <= 0) {
            m_threads = 1;
        }
    }

    double MacCpuFrequencySensor::readAverageFrequencyMHz() const {
        return m_mhz;
    }

    std::vector<double> MacCpuFrequencySensor::readPerThreadFrequencyMHz() const {
        if (m_threads <= 0) {
            return {};
        }
        return std::vector<double>(static_cast<std::size_t>(m_threads), m_mhz);
    }

} // namespace ny::infra::mac::sensor
