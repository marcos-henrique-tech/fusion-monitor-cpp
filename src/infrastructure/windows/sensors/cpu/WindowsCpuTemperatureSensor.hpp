// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * NyFusion Monitor
 * Copyright (C) 2026 Nyfari
 * SPDX-License-Identifier: GPL-3.0-or-later
 * @file WindowsCpuTemperatureSensor.hpp
 * Created by
 * @author Marcos Henrique
 * @date 12/02/2026
 *
 * @brief Temperatura da CPU no Windows.
 *        1) backends de baixo nível (ThermGuard -> PawnIO -> LHM) via CpuLowLevelService
 *        2) fallback sem driver: PDH Thermal Zone Information (nomes em inglês)
 *        3) fallback: WMI MSAcpi_ThermalZoneTemperature e
 *           Win32_PerfFormattedData_Counters_ThermalZoneInformation
 */
#pragma once
#ifndef NY_FUSION_MONITOR_WINDOWSCPUTEMPERATURESENSOR_HPP
#define NY_FUSION_MONITOR_WINDOWSCPUTEMPERATURESENSOR_HPP

#include <chrono>
#include <memory>
#include <string>
#include <vector>
#include "common/cpu/ICpuTemperatureSensor.hpp"

namespace ny::infra::windows::lowlevel {
    class CpuLowLevelService;
}

namespace ny::infra::windows::reader {
    class PdhThermalZoneReader;
}

namespace ny::infra::windows::sensor {

    class WindowsCpuTemperatureSensor final : public ny::infra::common::ICpuTemperatureSensor {
    public:
        /// Sem serviço: cria e atualiza o próprio CpuLowLevelService.
        WindowsCpuTemperatureSensor();
        /// Com serviço compartilhado: quem o possui chama update() antes deste sensor.
        explicit WindowsCpuTemperatureSensor(std::shared_ptr<ny::infra::windows::lowlevel::CpuLowLevelService> service);
        ~WindowsCpuTemperatureSensor() override;

        void update() override;

        double readAverageTemperatureCelsius() const override;
        std::vector<double> readPerCoreTemperatureCelsius() const override;
        [[nodiscard]] std::string source() const override;

    private:
        std::shared_ptr<ny::infra::windows::lowlevel::CpuLowLevelService> m_service;
        std::unique_ptr<ny::infra::windows::reader::PdhThermalZoneReader> m_pdhThermal;
        bool m_ownsService{ false };
        int m_coreCount{ 0 };
        std::chrono::steady_clock::time_point m_nextWmiAttempt{};

        double m_averageTemperature{ 0.0 };
        std::vector<double> m_perCoreTemperatures;
        std::string m_source;
    };

}

#endif //NY_FUSION_MONITOR_WINDOWSCPUTEMPERATURESENSOR_HPP
