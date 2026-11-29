// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
/**
 * NyFusion Monitor
 * Copyright (C) 2026 Nyfari
 * SPDX-License-Identifier: GPL-3.0-or-later
 * @file WindowsProviderFactory.hpp
 * Created by
 * @author Marcos Henrique
 * @date 12/02/2026
 *
 * @brief Cria os providers de hardware da plataforma Windows.
 */
#ifndef NY_FUSION_MONITOR_WINDOWSPROVIDERFACTORY_HPP
#define NY_FUSION_MONITOR_WINDOWSPROVIDERFACTORY_HPP

#include <memory>

namespace ny::domain::providers {
    class CPUProvider;
    class MemoryProvider;
    class GPUProvider;
}

namespace ny::infra::windows {

    class WindowsProviderFactory final {
    public:
        [[nodiscard]] std::unique_ptr<ny::domain::providers::CPUProvider>
        createCpuProvider() const;

        [[nodiscard]] std::unique_ptr<ny::domain::providers::MemoryProvider>
        createMemoryProvider() const;

        [[nodiscard]] std::unique_ptr<ny::domain::providers::GPUProvider>
        createGpuProvider() const;
    };

} // namespace ny::infra::windows

#endif //NY_FUSION_MONITOR_WINDOWSPROVIDERFACTORY_HPP
