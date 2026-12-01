// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * @file CpuLowLevelService.hpp
 * @author Marcos Henrique
 * @date 29/11/2026
 *
 * @brief Encadeia os backends de baixo nível (ThermGuard -> PawnIO -> LHM).
 *
 * Para cada grandeza (temperatura, consumo do pacote, consumo DRAM, fans) vale
 * o primeiro backend disponível que a fornecer. Backends indisponíveis são
 * re-testados periodicamente (ex.: o usuário abre o LHM com o app já aberto).
 */
#pragma once
#ifndef NY_FUSION_MONITOR_CPULOWLEVELSERVICE_HPP
#define NY_FUSION_MONITOR_CPULOWLEVELSERVICE_HPP

#include <chrono>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "ICpuLowLevelBackend.hpp"

namespace ny::infra::windows::lowlevel {

    class CpuLowLevelService final {
    public:
        /// Cadeia padrão: ThermGuard -> PawnIO -> LibreHardwareMonitor (WMI).
        CpuLowLevelService();
        explicit CpuLowLevelService(std::vector<std::unique_ptr<ICpuLowLevelBackend>> backends);
        ~CpuLowLevelService();

        CpuLowLevelService(const CpuLowLevelService&) = delete;
        CpuLowLevelService& operator=(const CpuLowLevelService&) = delete;

        /// Atualiza a amostra consolidada (chamar uma vez por ciclo de coleta).
        void update();

        [[nodiscard]] CpuLowLevelSample sample() const;

        /// Ex.: "temperatura: PawnIO; consumo: PawnIO; fans: PawnIO" ou "" se nada.
        [[nodiscard]] std::string source() const;

        /// Uma linha por backend: "PawnIO: <status>".
        [[nodiscard]] std::vector<std::string> statusLines() const;

    private:
        using Clock = std::chrono::steady_clock;

        struct Entry {
            std::unique_ptr<ICpuLowLevelBackend> backend;
            bool available{ false };
            Clock::time_point nextProbe{};
        };

        mutable std::mutex m_mutex;
        std::vector<Entry> m_entries;
        CpuLowLevelSample m_sample;
        std::string m_source;
    };

} // namespace ny::infra::windows::lowlevel

#endif // NY_FUSION_MONITOR_CPULOWLEVELSERVICE_HPP
