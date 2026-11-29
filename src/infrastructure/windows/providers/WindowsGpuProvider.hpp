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
 */
#ifndef NY_FUSION_MONITOR_WINDOWSGPUPROVIDER_HPP
#define NY_FUSION_MONITOR_WINDOWSGPUPROVIDER_HPP

#include "../domain/hardware/GPUInfo.hpp"
#include "../domain/providers/GPUProvider.hpp"

namespace ny::infra::windows {

    class WindowsGPUProvider final : public ny::domain::providers::GPUProvider {
    public:
        WindowsGPUProvider() = default;
        ~WindowsGPUProvider() override = default;

        ny::domain::hardware::GPUInfo collect() override;
    };

} // namespace ny::infra::windows

#endif //NY_FUSION_MONITOR_WINDOWSGPUPROVIDER_HPP
