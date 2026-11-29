// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * NyFusion Monitor
 * Copyright (C) 2026 Nyfari
 * SPDX-License-Identifier: GPL-3.0-or-later
 * @file DxgiAdapterReader.hpp
 * @author Marcos Henrique
 * @date 29/11/2026
 *
 * @brief Identificação da GPU via DXGI (independente de fabricante):
 *        nome, vendor, VRAM dedicada e versão do driver (UMD).
 */
#pragma once
#ifndef NY_FUSION_MONITOR_DXGIADAPTERREADER_HPP
#define NY_FUSION_MONITOR_DXGIADAPTERREADER_HPP

#include <cstdint>
#include <optional>
#include <string>

namespace ny::infra::windows::reader {

    struct DxgiAdapterInfo {
        std::string name;
        std::string vendor;            ///< "AMD", "NVIDIA", "Intel" ou id em hex
        std::uint32_t vendorId{ 0 };
        std::uint64_t dedicatedVideoMemoryBytes{ 0 };
        std::string driverVersion;     ///< ex.: "32.0.21045.29003"
    };

    class DxgiAdapterReader final {
    public:
        /**
         * Retorna o adaptador de hardware principal (ignora o Basic Render
         * Driver). Com preferredVendorId != 0 prioriza esse fabricante;
         * caso contrário escolhe o de maior VRAM dedicada.
         */
        [[nodiscard]] std::optional<DxgiAdapterInfo> readPrimaryAdapter(std::uint32_t preferredVendorId = 0) const;
    };

} // namespace ny::infra::windows::reader

#endif // NY_FUSION_MONITOR_DXGIADAPTERREADER_HPP
