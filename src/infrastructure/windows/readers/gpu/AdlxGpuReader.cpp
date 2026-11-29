// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * NyFusion Monitor
 * Copyright (C) 2026 Nyfari
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Header File Name: AdlxGpuReader.hpp
 * Source File Name: AdlxGpuReader.cpp
 * @author Marcos Henrique
 * @date 29/11/2026
 */
#include "AdlxGpuReader.hpp"

#include "ADLXHelper/Windows/Cpp/ADLXHelper.h"
#include "Include/IPerformanceMonitoring.h"

#include <mutex>

using namespace adlx;

namespace ny::infra::windows::reader {

    struct AdlxGpuReader::Impl {
        // Ordem importa: o helper (que descarrega a DLL no Terminate) precisa
        // ser destruído DEPOIS de todas as interfaces ADLX.
        ADLXHelper helper;
        IADLXGPUPtr gpu;
        IADLXPerformanceMonitoringServicesPtr perfServices;

        bool available{ false };
        std::string name;
        adlx_uint totalVramMB{ 0 };

        bool hasUsage{ false };
        bool hasClock{ false };
        bool hasTemperature{ false };
        bool hasHotspot{ false };
        bool hasBoardPower{ false };
        bool hasPower{ false };
        bool hasFan{ false };
        bool hasVram{ false };
        bool hasVoltage{ false };

        std::mutex mutex;

        Impl() { initialize(); }

        ~Impl() {
            perfServices = nullptr;
            gpu = nullptr;
            helper.Terminate();
        }

        void initialize() {
            if (ADLX_FAILED(helper.Initialize())) {
                return;
            }

            IADLXSystem* system = helper.GetSystemServices();
            if (system == nullptr) {
                return;
            }

            IADLXGPUListPtr gpus;
            if (ADLX_FAILED(system->GetGPUs(&gpus)) || gpus == nullptr || gpus->Empty()) {
                return;
            }

            // Prioriza a GPU dedicada; senão usa a primeira encontrada.
            for (adlx_uint i = gpus->Begin(); i != gpus->End(); ++i) {
                IADLXGPUPtr candidate;
                if (ADLX_FAILED(gpus->At(i, &candidate)) || candidate == nullptr) {
                    continue;
                }
                ADLX_GPU_TYPE type = GPUTYPE_UNDEFINED;
                candidate->Type(&type);
                if (gpu == nullptr || type == GPUTYPE_DISCRETE) {
                    gpu = candidate;
                    if (type == GPUTYPE_DISCRETE) {
                        break;
                    }
                }
            }

            if (gpu == nullptr) {
                return;
            }

            const char* gpuName = nullptr;
            if (ADLX_SUCCEEDED(gpu->Name(&gpuName)) && gpuName != nullptr) {
                name = gpuName;
            }
            gpu->TotalVRAM(&totalVramMB);

            if (ADLX_FAILED(system->GetPerformanceMonitoringServices(&perfServices)) || perfServices == nullptr) {
                return;
            }

            IADLXGPUMetricsSupportPtr support;
            if (ADLX_SUCCEEDED(perfServices->GetSupportedGPUMetrics(gpu, &support)) && support != nullptr) {
                // Cada consulta usa sua própria variável: a chamada precisa
                // acontecer ANTES de ler o valor (ordem de avaliação de
                // argumentos não é garantida em C++).
                auto supported = [](auto query) {
                    adlx_bool value = false;
                    const ADLX_RESULT res = query(&value);
                    return ADLX_SUCCEEDED(res) && value;
                };
                IADLXGPUMetricsSupport* s = support.GetPtr();
                hasUsage       = supported([s](adlx_bool* v) { return s->IsSupportedGPUUsage(v); });
                hasClock       = supported([s](adlx_bool* v) { return s->IsSupportedGPUClockSpeed(v); });
                hasTemperature = supported([s](adlx_bool* v) { return s->IsSupportedGPUTemperature(v); });
                hasHotspot     = supported([s](adlx_bool* v) { return s->IsSupportedGPUHotspotTemperature(v); });
                hasBoardPower  = supported([s](adlx_bool* v) { return s->IsSupportedGPUTotalBoardPower(v); });
                hasPower       = supported([s](adlx_bool* v) { return s->IsSupportedGPUPower(v); });
                hasFan         = supported([s](adlx_bool* v) { return s->IsSupportedGPUFanSpeed(v); });
                hasVram        = supported([s](adlx_bool* v) { return s->IsSupportedGPUVRAM(v); });
                hasVoltage     = supported([s](adlx_bool* v) { return s->IsSupportedGPUVoltage(v); });
            }

            available = true;
        }
    };

    AdlxGpuReader::AdlxGpuReader()
        : m_impl(std::make_unique<Impl>()) {
    }

    AdlxGpuReader::~AdlxGpuReader() = default;

    bool AdlxGpuReader::isAvailable() const noexcept {
        return m_impl && m_impl->available;
    }

    std::optional<AdlxGpuSample> AdlxGpuReader::read() {
        if (!isAvailable()) {
            return std::nullopt;
        }

        std::lock_guard lock(m_impl->mutex);
        auto& impl = *m_impl;

        AdlxGpuSample sample;
        sample.name = impl.name;
        sample.totalVramMB = impl.totalVramMB;

        IADLXGPUMetricsPtr metrics;
        if (ADLX_FAILED(impl.perfServices->GetCurrentGPUMetrics(impl.gpu, &metrics)) || metrics == nullptr) {
            return sample; // identificação ainda é útil
        }

        adlx_double d = 0.0;
        adlx_int i = 0;

        if (impl.hasUsage && ADLX_SUCCEEDED(metrics->GPUUsage(&d)))                    sample.usagePercent = d;
        if (impl.hasClock && ADLX_SUCCEEDED(metrics->GPUClockSpeed(&i)))               sample.clockMHz = i;
        if (impl.hasTemperature && ADLX_SUCCEEDED(metrics->GPUTemperature(&d)))        sample.temperatureCelsius = d;
        if (impl.hasHotspot && ADLX_SUCCEEDED(metrics->GPUHotspotTemperature(&d)))     sample.hotspotTemperatureCelsius = d;
        if (impl.hasBoardPower && ADLX_SUCCEEDED(metrics->GPUTotalBoardPower(&d)))     sample.powerWatts = d;
        else if (impl.hasPower && ADLX_SUCCEEDED(metrics->GPUPower(&d)))               sample.powerWatts = d;
        if (impl.hasFan && ADLX_SUCCEEDED(metrics->GPUFanSpeed(&i)))                   sample.fanRpm = i;
        if (impl.hasVram && ADLX_SUCCEEDED(metrics->GPUVRAM(&i)))                      sample.vramUsedMB = i;
        if (impl.hasVoltage && ADLX_SUCCEEDED(metrics->GPUVoltage(&i)))                sample.voltageMilliVolts = i;

        return sample;
    }

} // namespace ny::infra::windows::reader
