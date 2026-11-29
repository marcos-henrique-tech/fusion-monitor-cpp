// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
/**
 * NyFusion Monitor
 * Copyright (C) 2026 Nyfari
 * SPDX-License-Identifier: GPL-3.0-or-later
 * @file WindowsGPUProvider.hpp
 * Created by
 * @author Marcos Henrique
 * @date 12/02/2026
 *
 * @brief Provider de GPU para Windows.
 *
 * - Identificação (nome, vendor, VRAM, driver): DXGI, qualquer fabricante.
 * - Telemetria AMD (uso, clock, temperatura, consumo, fan, VRAM usada,
 *   voltagem): ADLX, carregado dinamicamente (amdadlx64.dll).
 * Sem GPU/ADLX o GPUInfo volta vazio ou só com a identificação.
 */
#ifndef NY_FUSION_MONITOR_WINDOWSGPUPROVIDER_HPP
#define NY_FUSION_MONITOR_WINDOWSGPUPROVIDER_HPP

#include <memory>
#include <optional>

#include "../domain/hardware/GPUInfo.hpp"
#include "../domain/providers/GPUProvider.hpp"
#include "windows/readers/gpu/DxgiAdapterReader.hpp"

namespace ny::infra::windows {

    namespace reader {
        class AdlxGpuReader;
    }

    class WindowsGPUProvider final : public ny::domain::providers::GPUProvider {
    public:
        WindowsGPUProvider();
        ~WindowsGPUProvider() override;

        ny::domain::hardware::GPUInfo collect() override;

    private:
        std::optional<reader::DxgiAdapterInfo> m_adapter;
        std::unique_ptr<reader::AdlxGpuReader> m_adlx;  ///< nullptr sem ADLX
    };

} // namespace ny::infra::windows

#endif //NY_FUSION_MONITOR_WINDOWSGPUPROVIDER_HPP
