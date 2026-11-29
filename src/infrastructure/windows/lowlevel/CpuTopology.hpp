// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * @file CpuTopology.hpp
 * @author Marcos Henrique
 * @date 29/11/2026
 *
 * @brief Um processador lógico representante de cada núcleo físico e de cada
 *        pacote (soquete). Leituras de MSR são feitas no processador em que a
 *        thread está rodando, então é preciso fixar a afinidade antes de ler.
 */
#pragma once
#ifndef NY_FUSION_MONITOR_CPUTOPOLOGY_HPP
#define NY_FUSION_MONITOR_CPUTOPOLOGY_HPP

#include <cstdint>
#include <vector>

namespace ny::infra::windows::lowlevel {

    struct LogicalCpuRef {
        std::uint16_t group{ 0 };
        std::uint64_t mask{ 0 }; ///< exatamente um bit ligado
    };

    struct CpuTopology {
        std::vector<LogicalCpuRef> physicalCores;
        std::vector<LogicalCpuRef> packages;

        static CpuTopology query();
    };

    /// Executa uma função com a thread atual fixada no processador indicado.
    class ScopedThreadAffinity final {
    public:
        explicit ScopedThreadAffinity(const LogicalCpuRef& cpu) noexcept;
        ~ScopedThreadAffinity();
        ScopedThreadAffinity(const ScopedThreadAffinity&) = delete;
        ScopedThreadAffinity& operator=(const ScopedThreadAffinity&) = delete;

        [[nodiscard]] bool ok() const noexcept { return m_ok; }

    private:
        bool m_ok{ false };
        std::uint16_t m_prevGroup{ 0 };
        std::uint64_t m_prevMask{ 0 };
    };

} // namespace ny::infra::windows::lowlevel

#endif // NY_FUSION_MONITOR_CPUTOPOLOGY_HPP
