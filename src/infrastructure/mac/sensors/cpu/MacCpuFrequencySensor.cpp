// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
#include "MacCpuFrequencySensor.hpp"
#include "mac/readers/MacSystemReader.hpp"

#include <chrono>
#include <pthread.h>
#include <sys/sysctl.h>

namespace ny::infra::mac::sensor {
namespace {

    int sysctlInt(const char* name, int fallback) {
        int v = 0;
        size_t n = sizeof(v);
        if (sysctlbyname(name, &v, &n, nullptr, 0) == 0 && v > 0) {
            return v;
        }
        return fallback;
    }

    // Cadeia dependente de ADD: latência de 1 ciclo no Intel (Broadwell/Xeon inclusive).
    // O unrolling reduz o peso do ramo do laço. asm volatile impede o compilador de apagar.
    [[gnu::noinline]] uint64_t addChain(uint64_t iters) {
        uint64_t x = 1;
        for (uint64_t i = 0; i < iters; ++i) {
            asm volatile(
                "add $1, %[x]\n\tadd $1, %[x]\n\tadd $1, %[x]\n\tadd $1, %[x]\n\t"
                "add $1, %[x]\n\tadd $1, %[x]\n\tadd $1, %[x]\n\tadd $1, %[x]\n\t"
                "add $1, %[x]\n\tadd $1, %[x]\n\tadd $1, %[x]\n\tadd $1, %[x]\n\t"
                "add $1, %[x]\n\tadd $1, %[x]\n\tadd $1, %[x]\n\tadd $1, %[x]\n\t"
                : [x] "+r"(x)
                :
                : "cc");
        }
        return x;
    }

} // namespace

    double MacCpuFrequencySensor::estimateEffectiveMhz() const {
        constexpr uint64_t kAddsPerIter = 16;
        // ~8–12 ms a 2,2 GHz: 16*1.6e6 ≈ 25,6e6 ciclos ≈ 11 ms.
        constexpr uint64_t kIters = 1'600'000;
        addChain(2048); // aquecimento (sai de C-state)
        const auto t0 = std::chrono::steady_clock::now();
        const volatile uint64_t sink = addChain(kIters);
        const auto t1 = std::chrono::steady_clock::now();
        (void)sink;
        const double ns = std::chrono::duration<double, std::nano>(t1 - t0).count();
        if (ns < 1.0e6) { // < 1 ms: medição inválida
            return 0.0;
        }
        const double hz = (static_cast<double>(kIters * kAddsPerIter) / ns) * 1.0e9;
        return hz / 1.0e6;
    }

    void MacCpuFrequencySensor::update() {
        using ny::infra::mac::reader::readSysctlInt;
        using ny::infra::mac::reader::readSysctlU64;

        const auto hz = readSysctlU64("hw.cpufrequency");
        m_nominalMhz = (hz > 0) ? (static_cast<double>(hz) / 1'000'000.0) : 2200.0;
        m_threads = readSysctlInt("hw.logicalcpu");
        if (m_threads <= 0) {
            m_threads = 1;
        }

        // Rácios XCPM (unidades de 100 MHz): neste Xeon min=8 (800), max=31 (3100).
        const int minRatio = sysctlInt("machdep.xcpm.hard_plimit_min_100mhz_ratio", 8);
        const int maxRatio = sysctlInt("machdep.xcpm.hard_plimit_max_100mhz_ratio", 31);
        m_minMhz = minRatio > 0 ? minRatio * 100 : 800;
        m_maxMhz = maxRatio > 0 ? maxRatio * 100 : static_cast<int>(m_nominalMhz);

        double estimated = estimateEffectiveMhz();
        if (estimated >= m_minMhz * 0.85 && estimated <= m_maxMhz * 1.10) {
            if (estimated < m_minMhz) estimated = m_minMhz;
            if (estimated > m_maxMhz) estimated = m_maxMhz;
            m_mhz = estimated;
            m_source = "estimativa por laço de instruções (~10 ms; não é o rácio XCPM instantâneo)";
        } else {
            m_mhz = m_nominalMhz;
            m_source = "sysctl hw.cpufrequency (nominal; estimativa do laço fora da faixa)";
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
