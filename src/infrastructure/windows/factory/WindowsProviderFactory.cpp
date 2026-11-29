// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * NyFusion Monitor
 * Copyright (C) 2026 Nyfari
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Header File Name: WindowsProviderFactory.hpp
 * Source File Name: WindowsProviderFactory.cpp
 * Created by
 * @author Marcos Henrique
 * @date 12/02/2026
 */
#include "WindowsProviderFactory.hpp"

#include "windows/providers/WindowsCpuProvider.hpp"
#include "windows/providers/WindowsGpuProvider.hpp"
#include "windows/providers/WindowsMemoryProvider.hpp"

namespace ny::infra::windows {

    std::unique_ptr<ny::domain::providers::CPUProvider>
    WindowsProviderFactory::createCpuProvider() const {
        return std::make_unique<WindowsCPUProvider>();
    }

    std::unique_ptr<ny::domain::providers::MemoryProvider>
    WindowsProviderFactory::createMemoryProvider() const {
        return std::make_unique<WindowsMemoryProvider>();
    }

    std::unique_ptr<ny::domain::providers::GPUProvider>
    WindowsProviderFactory::createGpuProvider() const {
        return std::make_unique<WindowsGPUProvider>();
    }

} // namespace ny::infra::windows
