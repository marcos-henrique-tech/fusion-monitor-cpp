// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * @file LhmWmiBackend.hpp
 * @author Marcos Henrique
 * @date 29/11/2026
 *
 * @brief Rota via LibreHardwareMonitor (MPL-2.0) rodando como processo à parte.
 *        Quando o LHM está aberto (como administrador) ele publica os sensores
 *        no namespace WMI root\LibreHardwareMonitor (classe Sensor).
 *        Nenhum código do LHM é linkado: apenas consultas WMI.
 */
#pragma once
#ifndef NY_FUSION_MONITOR_LHMWMIBACKEND_HPP
#define NY_FUSION_MONITOR_LHMWMIBACKEND_HPP

#include "ICpuLowLevelBackend.hpp"

namespace ny::infra::windows::lowlevel {

    class LhmWmiBackend final : public ICpuLowLevelBackend {
    public:
        LhmWmiBackend() = default;

        [[nodiscard]] std::string name() const override { return "LibreHardwareMonitor (WMI)"; }
        bool probe() override;
        std::optional<CpuLowLevelSample> read() override;
        [[nodiscard]] std::string status() const override { return m_status; }

    private:
        std::string m_status{ "ainda não verificado" };
    };

} // namespace ny::infra::windows::lowlevel

#endif // NY_FUSION_MONITOR_LHMWMIBACKEND_HPP
