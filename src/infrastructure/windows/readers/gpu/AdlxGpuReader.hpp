// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * NyFusion Monitor
 * Copyright (C) 2026 Nyfari
 * SPDX-License-Identifier: GPL-3.0-or-later
 * @file AdlxGpuReader.hpp
 * @author Marcos Henrique
 * @date 29/11/2026
 *
 * @brief Telemetria de GPUs AMD via ADLX (AMD Device Library eXtra).
 *
 * A biblioteca amdadlx64.dll (instalada pelo driver AMD Adrenalin) é
 * carregada dinamicamente pelo ADLXHelper; se não existir (GPU não AMD
 * ou driver antigo) o reader apenas fica indisponível.
 * Compilado somente quando NY_HAS_ADLX está definido (ver CMake).
 * Backend OPCIONAL (NY_ENABLE_ADLX, OFF por padrão): o SDK ADLX é coberto
 * pela licença proprietária da AMD, incompatível com distribuição GPL-3.
 * O backend padrão de GPU AMD é o AdlGpuReader (ADL).
 */
#pragma once
#ifndef NY_FUSION_MONITOR_ADLXGPUREADER_HPP
#define NY_FUSION_MONITOR_ADLXGPUREADER_HPP

#include <cstdint>
#include <memory>
#include <optional>
#include <string>

#include "windows/readers/gpu/GpuTelemetrySample.hpp"

namespace ny::infra::windows::reader {

    using AdlxGpuSample = GpuTelemetrySample;

    class AdlxGpuReader final {
    public:
        AdlxGpuReader();
        ~AdlxGpuReader();

        AdlxGpuReader(const AdlxGpuReader&) = delete;
        AdlxGpuReader& operator=(const AdlxGpuReader&) = delete;

        [[nodiscard]] bool isAvailable() const noexcept;
        [[nodiscard]] std::optional<AdlxGpuSample> read();

    private:
        struct Impl;
        std::unique_ptr<Impl> m_impl;
    };

} // namespace ny::infra::windows::reader

#endif // NY_FUSION_MONITOR_ADLXGPUREADER_HPP
