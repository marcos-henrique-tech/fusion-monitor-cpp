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
 * - Telemetria AMD, em ordem:
 *     1) ADL  (atiadlxx.dll do driver) — padrão
 *     2) ADLX (amdadlx64.dll) — só se compilado com NY_ENABLE_ADLX=ON, usado
 *        quando a ADL falha ou para completar métricas ausentes
 *     3) apenas DXGI
 */
#ifndef NY_FUSION_MONITOR_WINDOWSGPUPROVIDER_HPP
#define NY_FUSION_MONITOR_WINDOWSGPUPROVIDER_HPP

#include <memory>
#include <optional>
#include <string>

#include "../domain/hardware/GPUInfo.hpp"
#include "../domain/providers/GPUProvider.hpp"
#include "windows/readers/gpu/DxgiAdapterReader.hpp"

namespace ny::infra::windows {

    namespace reader {
        class AdlGpuReader;
        class AdlxGpuReader;
    }

    class WindowsGPUProvider final : public ny::domain::providers::GPUProvider {
    public:
        WindowsGPUProvider();
        ~WindowsGPUProvider() override;

        ny::domain::hardware::GPUInfo collect() override;

        /// Diagnóstico: quais backends estão ativos.
        [[nodiscard]] std::string backendStatus() const;

    private:
        std::optional<reader::DxgiAdapterInfo> m_adapter;
        std::unique_ptr<reader::AdlGpuReader> m_adl;    ///< nullptr sem GPU/driver AMD
        std::unique_ptr<reader::AdlxGpuReader> m_adlx;  ///< nullptr sem ADLX (ou não compilado)
    };

} // namespace ny::infra::windows

#endif //NY_FUSION_MONITOR_WINDOWSGPUPROVIDER_HPP
