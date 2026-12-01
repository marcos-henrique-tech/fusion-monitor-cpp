// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * NyFusion Monitor
 * @file ICpuLowLevelBackend.hpp
 * @author Marcos Henrique
 * @date 29/11/2026
 *
 * @brief Interface plugável para sensores de CPU de "baixo nível" no Windows
 *        (temperatura por DTS/MSR, consumo RAPL e fans do Super I/O).
 *
 * No Windows essas leituras exigem um driver de kernel (MSR / portas de I/O)
 * ou um processo auxiliar que já tenha esse acesso. Cada backend encapsula uma
 * dessas rotas e deve falhar de forma silenciosa quando ela não existir:
 *   - ThermGuardBackend : drivers próprios \\.\NyfariThermGuard / \\.\NyCpuTemp
 *   - PawnIoBackend     : driver assinado PawnIO + módulos IntelMSR/LpcIO
 *   - LhmWmiBackend     : LibreHardwareMonitor em execução (WMI)
 */
#pragma once
#ifndef NY_FUSION_MONITOR_ICPULOWLEVELBACKEND_HPP
#define NY_FUSION_MONITOR_ICPULOWLEVELBACKEND_HPP

#include <optional>
#include <string>
#include <vector>

#include "../domain/hardware/CPUInfo.hpp"

namespace ny::infra::windows::lowlevel {

    struct CpuLowLevelSample {
        std::optional<double> packageTemperatureCelsius;
        std::vector<double> coreTemperaturesCelsius;   ///< por núcleo físico
        std::optional<double> packagePowerWatts;
        std::optional<double> dramPowerWatts;
        std::vector<ny::domain::hardware::FanReading> fans;

        [[nodiscard]] bool hasTemperature() const noexcept {
            return packageTemperatureCelsius.has_value() || !coreTemperaturesCelsius.empty();
        }
        [[nodiscard]] bool empty() const noexcept {
            return !hasTemperature() && !packagePowerWatts && !dramPowerWatts && fans.empty();
        }
    };

    class ICpuLowLevelBackend {
    public:
        virtual ~ICpuLowLevelBackend() = default;

        /// Nome curto da rota (ex.: "PawnIO").
        [[nodiscard]] virtual std::string name() const = 0;

        /// Tenta abrir/inicializar a rota. Deve ser barato quando ela não existe.
        virtual bool probe() = 0;

        /// Faz uma leitura. std::nullopt indica que a rota deixou de responder.
        virtual std::optional<CpuLowLevelSample> read() = 0;

        /// Descrição legível do estado atual (para diagnóstico / logs).
        [[nodiscard]] virtual std::string status() const = 0;
    };

} // namespace ny::infra::windows::lowlevel

#endif // NY_FUSION_MONITOR_ICPULOWLEVELBACKEND_HPP
