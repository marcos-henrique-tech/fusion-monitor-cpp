// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * NyFusion Monitor
 * Copyright (C) 2026 Nyfari
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Header File Name: WindowsGPUProvider.hpp
 * Source File Name: WindowsGPUProvider.cpp
 * Created by
 * @author Marcos Henrique
 * @date 12/02/2026
 */
#include "WindowsGpuProvider.hpp"

namespace ny::infra::windows {

    ny::domain::hardware::GPUInfo WindowsGPUProvider::collect() {
        // Ainda sem backend de GPU: retorna GPUInfo vazio (UI mostra "Indisponivel").
        return ny::domain::hardware::GPUInfo{};
    }

} // namespace ny::infra::windows
