// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * @file ThermGuardBackend.hpp
 * @author Marcos Henrique
 * @date 29/11/2026
 *
 * @brief Rota dos drivers próprios da Nyfari:
 *   - \\.\NyfariThermGuard : IOCTL_THERMGUARD_QUERY_CPU_INFO (temperatura + PowerMilliWatts)
 *   - \\.\NyCpuTemp        : IOCTL_READ_CPU_TEMPERATURE (pacote = -1, núcleos >= 0)
 * Os drivers precisam estar instalados e carregados (não são instalados pelo app).
 */
#pragma once
#ifndef NY_FUSION_MONITOR_THERMGUARDBACKEND_HPP
#define NY_FUSION_MONITOR_THERMGUARDBACKEND_HPP

#include "ICpuLowLevelBackend.hpp"

namespace ny::infra::windows::lowlevel {

    class ThermGuardBackend final : public ICpuLowLevelBackend {
    public:
        ThermGuardBackend() = default;

        [[nodiscard]] std::string name() const override { return "ThermGuard"; }
        bool probe() override;
        std::optional<CpuLowLevelSample> read() override;
        [[nodiscard]] std::string status() const override { return m_status; }

    private:
        bool m_hasThermGuard{ false };
        bool m_hasNyCpuTemp{ false };
        int m_physicalCores{ 0 };
        std::string m_status{ "ainda não verificado" };
    };

} // namespace ny::infra::windows::lowlevel

#endif // NY_FUSION_MONITOR_THERMGUARDBACKEND_HPP
