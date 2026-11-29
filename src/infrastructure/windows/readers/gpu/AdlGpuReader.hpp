// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * @file AdlGpuReader.hpp
 * @author Marcos Henrique
 * @date 29/11/2026
 *
 * @brief Telemetria de GPUs AMD via ADL (atiadlxx.dll do driver, carregada em
 *        tempo de execução). Backend padrão de GPU AMD no Windows.
 *
 * Fluxo:
 *  - ADL2_Main_Control_Create -> enumera adaptadores AMD (dedup por barramento)
 *  - ASICFamilyId (ADL2_GcnAsicInfo_Get) define a escolha do sensor de consumo
 *  - Métricas ao vivo via PMLog: ADL2_Device_PMLog_Device_Create +
 *    ADL2_Adapter_PMLog_Support_Get + ADL2_Adapter_PMLog_Start, lendo o bloco
 *    compartilhado preenchido pelo driver; fallback ADL2_New_QueryPMLogData_Get
 *  - VRAM: total via ADL2_Adapter_MemoryInfoX4_Get, usada via
 *    ADL2_Adapter_DedicatedVRAMUsage_Get (MB)
 * Sem driver AMD / sem GPU AMD o reader apenas fica indisponível.
 */
#pragma once
#ifndef NY_FUSION_MONITOR_ADLGPUREADER_HPP
#define NY_FUSION_MONITOR_ADLGPUREADER_HPP

#include <memory>
#include <optional>
#include <string>

#include "windows/readers/gpu/GpuTelemetrySample.hpp"

namespace ny::infra::windows::reader {

    class AdlGpuReader final {
    public:
        AdlGpuReader();
        ~AdlGpuReader();

        AdlGpuReader(const AdlGpuReader&) = delete;
        AdlGpuReader& operator=(const AdlGpuReader&) = delete;

        [[nodiscard]] bool isAvailable() const noexcept;
        [[nodiscard]] std::optional<GpuTelemetrySample> read();

        /// Diagnóstico: adaptador, família, modo do PMLog ou motivo da indisponibilidade.
        [[nodiscard]] std::string status() const;
        [[nodiscard]] int asicFamilyId() const noexcept;

    private:
        struct Impl;
        std::unique_ptr<Impl> m_impl;
    };

} // namespace ny::infra::windows::reader

#endif // NY_FUSION_MONITOR_ADLGPUREADER_HPP
