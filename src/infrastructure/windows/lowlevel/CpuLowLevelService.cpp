// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * @file CpuLowLevelService.cpp
 * @author Marcos Henrique
 * @date 29/11/2026
 */
#include "CpuLowLevelService.hpp"

#include "ny/log/Logger.hpp"
#include "windows/lowlevel/LhmWmiBackend.hpp"
#include "windows/lowlevel/PawnIoBackend.hpp"
#include "windows/lowlevel/ThermGuardBackend.hpp"

namespace ny::infra::windows::lowlevel {

    namespace {
        constexpr auto kReprobeInterval = std::chrono::seconds(30);
        constexpr auto kRetryAfterFailure = std::chrono::seconds(5);

        void appendSource(std::string& out, const char* what, const std::string& who) {
            if (!out.empty()) {
                out += "; ";
            }
            out += what;
            out += ": ";
            out += who;
        }
    } // namespace

    CpuLowLevelService::CpuLowLevelService() {
        m_entries.push_back({ std::make_unique<ThermGuardBackend>() });
        m_entries.push_back({ std::make_unique<PawnIoBackend>() });
        m_entries.push_back({ std::make_unique<LhmWmiBackend>() });
    }

    CpuLowLevelService::CpuLowLevelService(std::vector<std::unique_ptr<ICpuLowLevelBackend>> backends) {
        for (auto& backend : backends) {
            if (backend) {
                m_entries.push_back({ std::move(backend) });
            }
        }
    }

    CpuLowLevelService::~CpuLowLevelService() = default;

    void CpuLowLevelService::update() {
        std::lock_guard lock(m_mutex);

        const auto now = Clock::now();
        CpuLowLevelSample merged;
        std::string tempSrc, powerSrc, dramSrc, fanSrc;

        for (auto& entry : m_entries) {
            if (!entry.available) {
                if (now < entry.nextProbe) {
                    continue;
                }
                entry.available = entry.backend->probe();
                ny::log::Logger::log(
                    entry.available ? ny::log::Level::Info : ny::log::Level::Debug,
                    "CpuLowLevelService",
                    entry.backend->name() + ": " + entry.backend->status());
                if (!entry.available) {
                    entry.nextProbe = now + kReprobeInterval;
                    continue;
                }
            }

            auto sample = entry.backend->read();
            if (!sample.has_value()) {
                ny::log::Logger::log(ny::log::Level::Warn, "CpuLowLevelService",
                    entry.backend->name() + " parou de responder: " + entry.backend->status());
                entry.available = false;
                entry.nextProbe = now + kRetryAfterFailure;
                continue;
            }

            const std::string who = entry.backend->name();
            if (!merged.hasTemperature() && sample->hasTemperature()) {
                merged.packageTemperatureCelsius = sample->packageTemperatureCelsius;
                merged.coreTemperaturesCelsius = std::move(sample->coreTemperaturesCelsius);
                tempSrc = who;
            }
            if (!merged.packagePowerWatts && sample->packagePowerWatts) {
                merged.packagePowerWatts = sample->packagePowerWatts;
                powerSrc = who;
            }
            if (!merged.dramPowerWatts && sample->dramPowerWatts) {
                merged.dramPowerWatts = sample->dramPowerWatts;
                dramSrc = who;
            }
            if (merged.fans.empty() && !sample->fans.empty()) {
                merged.fans = std::move(sample->fans);
                fanSrc = who;
            }
        }

        std::string source;
        if (!tempSrc.empty()) appendSource(source, "temperatura", tempSrc);
        if (!powerSrc.empty()) appendSource(source, "consumo", powerSrc);
        if (!dramSrc.empty()) appendSource(source, "DRAM", dramSrc);
        if (!fanSrc.empty()) appendSource(source, "fans", fanSrc);

        m_sample = std::move(merged);
        m_source = std::move(source);
    }

    CpuLowLevelSample CpuLowLevelService::sample() const {
        std::lock_guard lock(m_mutex);
        return m_sample;
    }

    std::string CpuLowLevelService::source() const {
        std::lock_guard lock(m_mutex);
        return m_source;
    }

    std::vector<std::string> CpuLowLevelService::statusLines() const {
        std::lock_guard lock(m_mutex);
        std::vector<std::string> lines;
        for (const auto& entry : m_entries) {
            lines.push_back(entry.backend->name() + ": " + entry.backend->status());
        }
        return lines;
    }

} // namespace ny::infra::windows::lowlevel
