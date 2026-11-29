// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * NyFusion Monitor
 * Copyright (C) 2026 Nyfari
 * SPDX-License-Identifier: GPL-3.0-or-later
 * @file PdhProcessorFrequencyReader.hpp
 * @author Marcos Henrique
 * @date 29/11/2026
 *
 * @brief Frequência ATUAL (tempo real) de cada processador lógico via PDH.
 *
 * Usa o contador (nome em inglês, independente do idioma do Windows):
 *   \Processor Information(*)\% Processor Performance
 *
 * Esse contador é medido pelo hardware (APERF/MPERF) e representa a
 * frequência efetiva em relação à frequência NOMINAL (base) da CPU,
 * podendo passar de 100% com turbo boost. Logo:
 *
 *   Frequência atual = (% Processor Performance / 100) x frequência base
 *
 * (mesmo cálculo usado pelo Gerenciador de Tarefas). Atenção: o contador
 * "Processor Frequency" NÃO é a base — ele reporta o P-state atual
 * solicitado (ex.: 1200 MHz em idle) e não deve ser multiplicado aqui.
 */
#pragma once
#ifndef NY_FUSION_MONITOR_PDHPROCESSORFREQUENCYREADER_HPP
#define NY_FUSION_MONITOR_PDHPROCESSORFREQUENCYREADER_HPP

#include <mutex>
#include <optional>
#include <vector>

namespace ny::infra::windows::reader {

    struct ProcessorFrequencySample {
        std::vector<double> perLogicalMHz;  ///< ordenado por (grupo, índice)
        double averageMHz{ 0.0 };
    };

    class PdhProcessorFrequencyReader final {
    public:
        PdhProcessorFrequencyReader();
        ~PdhProcessorFrequencyReader();

        PdhProcessorFrequencyReader(const PdhProcessorFrequencyReader&) = delete;
        PdhProcessorFrequencyReader& operator=(const PdhProcessorFrequencyReader&) = delete;

        [[nodiscard]] bool isAvailable() const noexcept { return m_available; }

        /**
         * @param baseMHz frequência nominal (base) da CPU, ex.: MaxMhz de
         *        CallNtPowerInformation ou ~MHz do registro.
         */
        [[nodiscard]] std::optional<ProcessorFrequencySample> read(double baseMHz);

    private:
        // PDH_HQUERY / PDH_HCOUNTER são HANDLEs; mantidos como void* para não
        // expor <pdh.h>/<windows.h> no header.
        void* m_query{ nullptr };
        void* m_performanceCounter{ nullptr };
        bool m_available{ false };
        std::vector<double> m_lastPercent;  ///< último valor válido por instância
        std::mutex m_mutex;
    };

} // namespace ny::infra::windows::reader

#endif // NY_FUSION_MONITOR_PDHPROCESSORFREQUENCYREADER_HPP
