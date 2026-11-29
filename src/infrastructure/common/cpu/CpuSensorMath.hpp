// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * NyFusion Monitor
 * @file CpuSensorMath.hpp
 * @author Marcos Henrique
 * @date 29/11/2026
 *
 * @brief Cálculos de sensores de CPU independentes de plataforma.
 *
 * - Temperatura Intel via DTS: temperatura = TjMax - leitura digital
 *     IA32_THERM_STATUS (0x19C, por núcleo) / IA32_PACKAGE_THERM_STATUS (0x1B1)
 *       bits 22:16 = Digital Readout (graus abaixo do TjMax), bit 31 = Reading Valid
 *     MSR_TEMPERATURE_TARGET (0x1A2) bits 23:16 = TjMax
 * - Consumo via RAPL: contador de energia acumulada -> watts
 *     MSR_RAPL_POWER_UNIT (0x606) bits 12:8 = ESU (unidade = 1/2^ESU J)
 *     MSR_PKG_ENERGY_STATUS (0x611) / MSR_DRAM_ENERGY_STATUS (0x619): 32 bits, dá a volta
 *   No Linux o mesmo contador é exposto em /sys/class/powercap/intel-rapl:N/energy_uj.
 */
#pragma once
#ifndef NY_FUSION_MONITOR_CPUSENSORMATH_HPP
#define NY_FUSION_MONITOR_CPUSENSORMATH_HPP

#include <chrono>
#include <cstdint>
#include <optional>

namespace ny::infra::common::cpu {

    // ── Endereços de MSR (Intel) ────────────────────────────────────────────
    inline constexpr std::uint32_t kMsrIa32ThermStatus        = 0x19C;
    inline constexpr std::uint32_t kMsrIa32PackageThermStatus = 0x1B1;
    inline constexpr std::uint32_t kMsrTemperatureTarget      = 0x1A2;
    inline constexpr std::uint32_t kMsrRaplPowerUnit          = 0x606;
    inline constexpr std::uint32_t kMsrPkgEnergyStatus        = 0x611;
    inline constexpr std::uint32_t kMsrDramEnergyStatus       = 0x619;

    /// TjMax a partir de MSR_TEMPERATURE_TARGET (0x1A2). Retorna 100 se o campo vier zerado.
    [[nodiscard]] inline int tjMaxFromTemperatureTarget(std::uint64_t msr) noexcept {
        const int tjMax = static_cast<int>((msr >> 16) & 0xFF);
        return tjMax > 0 ? tjMax : 100;
    }

    /**
     * Temperatura em °C a partir de IA32_THERM_STATUS / IA32_PACKAGE_THERM_STATUS.
     * @param requireValidBit true para 0x19C (bit 31 = Reading Valid). O registro
     *        de pacote (0x1B1) não possui esse bit.
     */
    [[nodiscard]] inline std::optional<double>
    temperatureFromThermStatus(std::uint64_t msr, int tjMax, bool requireValidBit) noexcept {
        if (requireValidBit && (msr & (1ull << 31)) == 0) {
            return std::nullopt;
        }
        const int readout = static_cast<int>((msr >> 16) & 0x7F);
        const double celsius = static_cast<double>(tjMax - readout);
        if (celsius <= 0.0 || celsius > 150.0) {
            return std::nullopt;
        }
        return celsius;
    }

    /// Unidade de energia RAPL (joules por incremento) a partir de MSR_RAPL_POWER_UNIT (0x606).
    [[nodiscard]] inline double raplEnergyUnitJoules(std::uint64_t powerUnitMsr) noexcept {
        const unsigned esu = static_cast<unsigned>((powerUnitMsr >> 8) & 0x1F);
        return 1.0 / static_cast<double>(1ull << esu);
    }

    /**
     * Unidade de energia do domínio DRAM. Em Xeons de servidor (Haswell-EP,
     * Broadwell-EP/DE, Skylake-SP, Xeon Phi...) a DRAM usa unidade fixa de
     * 15,3 µJ (1/2^16 J) em vez da ESU do 0x606.
     */
    [[nodiscard]] inline double raplDramEnergyUnitJoules(std::uint64_t powerUnitMsr,
                                                         unsigned family, unsigned model) noexcept {
        if (family == 6) {
            switch (model) {
                case 0x3F: // Haswell-EP (Xeon E5 v3)
                case 0x4F: // Broadwell-EP
                case 0x56: // Broadwell-DE
                case 0x55: // Skylake-SP / Cascade Lake
                case 0x57: // Xeon Phi KNL
                case 0x85: // Xeon Phi KNM
                    return 1.0 / 65536.0;
                default:
                    break;
            }
        }
        return raplEnergyUnitJoules(powerUnitMsr);
    }

    /**
     * Converte um contador de energia acumulada (que dá a volta) em potência média.
     * Uso: chame update() a cada leitura; a primeira chamada só armazena a amostra.
     */
    class EnergyRateMeter final {
    public:
        using Clock = std::chrono::steady_clock;

        /// @param wrapRangeJoules energia equivalente a uma volta completa do contador.
        explicit EnergyRateMeter(double wrapRangeJoules = 0.0) noexcept
            : m_wrapRangeJoules(wrapRangeJoules) {}

        void setWrapRange(double wrapRangeJoules) noexcept { m_wrapRangeJoules = wrapRangeJoules; }

        std::optional<double> update(double energyJoules, Clock::time_point now = Clock::now()) noexcept {
            if (!m_hasPrevious) {
                m_previousEnergy = energyJoules;
                m_previousTime = now;
                m_hasPrevious = true;
                return std::nullopt;
            }

            const double seconds = std::chrono::duration<double>(now - m_previousTime).count();
            if (seconds < 0.05) {
                return m_lastWatts; // intervalo curto demais: mantém o último valor
            }

            double delta = energyJoules - m_previousEnergy;
            if (delta < 0.0) {
                if (m_wrapRangeJoules <= 0.0) {
                    reset();
                    return std::nullopt;
                }
                delta += m_wrapRangeJoules;
            }

            m_previousEnergy = energyJoules;
            m_previousTime = now;
            m_lastWatts = delta / seconds;
            return m_lastWatts;
        }

        void reset() noexcept {
            m_hasPrevious = false;
            m_lastWatts.reset();
        }

    private:
        double m_wrapRangeJoules{ 0.0 };
        double m_previousEnergy{ 0.0 };
        Clock::time_point m_previousTime{};
        bool m_hasPrevious{ false };
        std::optional<double> m_lastWatts;
    };

} // namespace ny::infra::common::cpu

#endif // NY_FUSION_MONITOR_CPUSENSORMATH_HPP
