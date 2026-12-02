// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <memory>
#include "providers/GPUProvider.hpp"
#include "mac/smc/MacSmcClient.hpp"

namespace ny::infra::mac {

    /// GPU via IOKit IOAccelerator (PerformanceStatistics) + fallback de temperatura SMC.
    class MacGPUProvider final : public ny::domain::providers::GPUProvider {
    public:
        explicit MacGPUProvider(std::shared_ptr<ny::infra::mac::smc::MacSmcClient> smc = {});
        ny::domain::hardware::GPUInfo collect() override;

    private:
        std::shared_ptr<ny::infra::mac::smc::MacSmcClient> m_smc;
        std::uint64_t m_cachedTotalBytes{0};
        std::string m_cachedModel;
        std::string m_cachedVendor;
        std::string m_cachedDriver;
    };

} // namespace ny::infra::mac
