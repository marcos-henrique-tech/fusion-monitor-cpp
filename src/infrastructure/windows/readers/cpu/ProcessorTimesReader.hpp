// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * NyFusion Monitor
 * Copyright (C) 2026 Nyfari
 * SPDX-License-Identifier: GPL-3.0-or-later
 * @file ProcessorTimesReader.hpp
 * @author Marcos Henrique
 * @date 29/11/2026
 *
 * @brief Tempos (idle/total) de cada processador lógico via
 *        NtQuerySystemInformation(SystemProcessorPerformanceInformation).
 *
 * Equivalente Windows de /proc/stat por CPU. A função é resolvida
 * dinamicamente em ntdll.dll (sem dependência de ntdll.lib).
 * Observação: retorna os processadores do grupo do processo (até 64 CPUs).
 */
#pragma once
#ifndef NY_FUSION_MONITOR_PROCESSORTIMESREADER_HPP
#define NY_FUSION_MONITOR_PROCESSORTIMESREADER_HPP

#include <cstdint>
#include <optional>
#include <vector>

namespace ny::infra::windows::reader {

    struct ProcessorTimes {
        std::uint64_t idle{ 0 };
        std::uint64_t total{ 0 }; ///< kernel (inclui idle) + user
    };

    class ProcessorTimesReader final {
    public:
        [[nodiscard]] std::optional<std::vector<ProcessorTimes>> read() const;
    };

} // namespace ny::infra::windows::reader

#endif // NY_FUSION_MONITOR_PROCESSORTIMESREADER_HPP
