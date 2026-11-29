// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * NyFusion Monitor
 * Copyright (C) 2026 Nyfari
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Header File Name: PdhProcessorFrequencyReader.hpp
 * Source File Name: PdhProcessorFrequencyReader.cpp
 * @author Marcos Henrique
 * @date 29/11/2026
 */
#include "PdhProcessorFrequencyReader.hpp"

#include <windows.h>
#include <pdh.h>
#include <pdhmsg.h>

#include <cwchar>
#include <map>
#include <utility>

namespace ny::infra::windows::reader {

    namespace {

        using InstanceKey = std::pair<int, int>; // (grupo, índice do processador)

        struct InstanceValue {
            double value{ 0.0 };
            bool valid{ false };
        };

        /**
         * Lê o array formatado de um contador wildcard e devolve um mapa
         * ordenado (grupo, índice) -> valor, ignorando as instâncias "_Total".
         * Instâncias sem dado válido são mantidas (valid=false) para não
         * deslocar os índices dos processadores.
         */
        bool readCounterArray(PDH_HCOUNTER counter, DWORD format, std::map<InstanceKey, InstanceValue>& out) {
            DWORD bufferSize = 0;
            DWORD itemCount = 0;

            PDH_STATUS status = PdhGetFormattedCounterArrayW(counter, format, &bufferSize, &itemCount, nullptr);
            if (status != PDH_MORE_DATA || bufferSize == 0) {
                return false;
            }

            std::vector<BYTE> buffer(bufferSize);
            auto* items = reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(buffer.data());

            status = PdhGetFormattedCounterArrayW(counter, format, &bufferSize, &itemCount, items);
            if (status != ERROR_SUCCESS) {
                return false;
            }

            for (DWORD i = 0; i < itemCount; ++i) {
                const wchar_t* name = items[i].szName;
                if (name == nullptr || std::wcsstr(name, L"_Total") != nullptr) {
                    continue;
                }

                int group = 0;
                int index = 0;
                if (swscanf_s(name, L"%d,%d", &group, &index) != 2) {
                    continue;
                }

                const auto cstatus = items[i].FmtValue.CStatus;
                InstanceValue v;
                v.valid = (cstatus == PDH_CSTATUS_VALID_DATA || cstatus == PDH_CSTATUS_NEW_DATA);
                v.value = v.valid ? items[i].FmtValue.doubleValue : 0.0;
                out[{ group, index }] = v;
            }

            return !out.empty();
        }

    } // namespace

    PdhProcessorFrequencyReader::PdhProcessorFrequencyReader() {
        PDH_HQUERY query = nullptr;
        if (PdhOpenQueryW(nullptr, 0, &query) != ERROR_SUCCESS) {
            return;
        }

        PDH_HCOUNTER performance = nullptr;
        if (PdhAddEnglishCounterW(query,
                L"\\Processor Information(*)\\% Processor Performance",
                0, &performance) != ERROR_SUCCESS) {
            PdhCloseQuery(query);
            return;
        }

        // Primeira coleta: contadores de taxa precisam de duas amostras.
        PdhCollectQueryData(query);

        m_query = query;
        m_performanceCounter = performance;
        m_available = true;
    }

    PdhProcessorFrequencyReader::~PdhProcessorFrequencyReader() {
        if (m_query != nullptr) {
            PdhCloseQuery(static_cast<PDH_HQUERY>(m_query));
        }
    }

    std::optional<ProcessorFrequencySample>
    PdhProcessorFrequencyReader::read(double baseMHz) {
        std::lock_guard lock(m_mutex);

        if (!m_available || baseMHz <= 0.0) {
            return std::nullopt;
        }

        if (PdhCollectQueryData(static_cast<PDH_HQUERY>(m_query)) != ERROR_SUCCESS) {
            return std::nullopt;
        }

        std::map<InstanceKey, InstanceValue> performance;
        if (!readCounterArray(static_cast<PDH_HCOUNTER>(m_performanceCounter),
                PDH_FMT_DOUBLE | PDH_FMT_NOCAP100, performance)) {
            return std::nullopt;
        }

        // A primeira coleta após abrir a query cobre um intervalo minúsculo e
        // gera valores espúrios (0 ou > 7 GHz). Descarta e usa o fallback.
        if (m_lastPercent.size() != performance.size()) {
            m_lastPercent.assign(performance.size(), 0.0);
            return std::nullopt;
        }

        ProcessorFrequencySample sample;
        sample.perLogicalMHz.reserve(performance.size());

        double sum = 0.0;
        bool missingInstance = false;
        std::size_t i = 0;
        for (const auto& [key, v] : performance) {
            if (v.valid) {
                m_lastPercent[i] = v.value;
            } else if (m_lastPercent[i] <= 0.0) {
                missingInstance = true; // ainda sem amostra válida (ex.: logo após abrir a query)
            }
            const double currentMHz = (m_lastPercent[i] / 100.0) * baseMHz;
            sample.perLogicalMHz.push_back(currentMHz);
            sum += currentMHz;
            ++i;
        }

        // Sem dado para algum processador: deixa o sensor usar o fallback
        // nesta leitura em vez de exibir 0 MHz.
        if (sum <= 0.0 || missingInstance) {
            return std::nullopt;
        }

        sample.averageMHz = sum / static_cast<double>(sample.perLogicalMHz.size());
        return sample;
    }

} // namespace ny::infra::windows::reader
