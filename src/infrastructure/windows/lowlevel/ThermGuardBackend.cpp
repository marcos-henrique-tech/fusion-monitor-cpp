// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * @file ThermGuardBackend.cpp
 * @author Marcos Henrique
 * @date 29/11/2026
 */
#include "ThermGuardBackend.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include "windows/lowlevel/CpuTopology.hpp"
#include "windows/readers/cpu/KernelCpuTempReader.hpp"
#include "windows/readers/cpu/ThermGuardCpuReader.hpp"

namespace ny::infra::windows::lowlevel {

    namespace {
        /// Verifica se o device existe sem gerar logs (os readers logam cada falha).
        DWORD tryOpen(const wchar_t* path) {
            HANDLE h = CreateFileW(path, GENERIC_READ | GENERIC_WRITE,
                FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (h == INVALID_HANDLE_VALUE) {
                return GetLastError();
            }
            CloseHandle(h);
            return ERROR_SUCCESS;
        }

        bool plausible(double celsius) { return celsius > 0.0 && celsius < 150.0; }
    } // namespace

    bool ThermGuardBackend::probe() {
        const DWORD tg = tryOpen(L"\\\\.\\NyfariThermGuard");
        const DWORD ny = tryOpen(L"\\\\.\\NyCpuTemp");
        m_hasThermGuard = (tg == ERROR_SUCCESS);
        m_hasNyCpuTemp = (ny == ERROR_SUCCESS);
        m_physicalCores = static_cast<int>(CpuTopology::query().physicalCores.size());

        if (!m_hasThermGuard && !m_hasNyCpuTemp) {
            if (tg == ERROR_ACCESS_DENIED || ny == ERROR_ACCESS_DENIED) {
                m_status = "driver presente, mas acesso negado (requer administrador)";
            } else {
                m_status = "drivers NyfariThermGuard/NyCpuTemp não instalados";
            }
            return false;
        }

        m_status = std::string("ativo (") + (m_hasThermGuard ? "NyfariThermGuard" : "")
            + (m_hasThermGuard && m_hasNyCpuTemp ? " + " : "")
            + (m_hasNyCpuTemp ? "NyCpuTemp" : "") + ")";
        return true;
    }

    std::optional<CpuLowLevelSample> ThermGuardBackend::read() {
        CpuLowLevelSample sample;
        bool responded = false;

        if (m_hasThermGuard) {
            reader::ThermGuardCpuReader tg;
            if (auto info = tg.readCpuInfo(); info.has_value()) {
                responded = true;
                if (plausible(info->temperatureC)) {
                    sample.packageTemperatureCelsius = static_cast<double>(info->temperatureC);
                }
                if (info->powerMilliWatts > 0) {
                    sample.packagePowerWatts = static_cast<double>(info->powerMilliWatts) / 1000.0;
                }
            }
        }

        if (m_hasNyCpuTemp) {
            if (!sample.packageTemperatureCelsius) {
                if (auto pkg = reader::KernelCpuTempReader::readTemperatureCelsius(-1); pkg && plausible(*pkg)) {
                    sample.packageTemperatureCelsius = *pkg;
                    responded = true;
                }
            }
            for (int core = 0; core < m_physicalCores; ++core) {
                auto t = reader::KernelCpuTempReader::readTemperatureCelsius(core);
                if (!t || !plausible(*t)) {
                    sample.coreTemperaturesCelsius.clear();
                    break;
                }
                responded = true;
                sample.coreTemperaturesCelsius.push_back(*t);
            }
        }

        if (!responded) {
            m_status = "driver aberto, mas sem resposta às IOCTLs";
            return std::nullopt;
        }
        return sample;
    }

} // namespace ny::infra::windows::lowlevel
