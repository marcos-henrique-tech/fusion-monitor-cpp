// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * NyFusion Monitor
 * Copyright (C) 2026 Nyfari
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Header File Name: ProcessorTimesReader.hpp
 * Source File Name: ProcessorTimesReader.cpp
 * @author Marcos Henrique
 * @date 29/11/2026
 */
#include "ProcessorTimesReader.hpp"

#include <windows.h>

namespace ny::infra::windows::reader {

    namespace {

        // Layout documentado de SYSTEM_PROCESSOR_PERFORMANCE_INFORMATION (winternl.h).
        struct SystemProcessorPerformanceInformation {
            LARGE_INTEGER IdleTime;
            LARGE_INTEGER KernelTime;
            LARGE_INTEGER UserTime;
            LARGE_INTEGER DpcTime;
            LARGE_INTEGER InterruptTime;
            ULONG InterruptCount;
        };

        constexpr ULONG kSystemProcessorPerformanceInformation = 8;

        using NtQuerySystemInformationFn = LONG(NTAPI*)(ULONG, PVOID, ULONG, PULONG);

        NtQuerySystemInformationFn resolveNtQuerySystemInformation() {
            static const NtQuerySystemInformationFn fn = [] {
                HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
                if (ntdll == nullptr) {
                    return static_cast<NtQuerySystemInformationFn>(nullptr);
                }
                return reinterpret_cast<NtQuerySystemInformationFn>(
                    reinterpret_cast<void*>(GetProcAddress(ntdll, "NtQuerySystemInformation")));
            }();
            return fn;
        }

    } // namespace

    std::optional<std::vector<ProcessorTimes>> ProcessorTimesReader::read() const {
        const auto ntQuery = resolveNtQuerySystemInformation();
        if (ntQuery == nullptr) {
            return std::nullopt;
        }

        // Máximo de 64 processadores por grupo.
        std::vector<SystemProcessorPerformanceInformation> buffer(64);
        ULONG returned = 0;

        const LONG status = ntQuery(
            kSystemProcessorPerformanceInformation,
            buffer.data(),
            static_cast<ULONG>(buffer.size() * sizeof(SystemProcessorPerformanceInformation)),
            &returned);

        if (status < 0 || returned < sizeof(SystemProcessorPerformanceInformation)) {
            return std::nullopt;
        }

        const std::size_t count = returned / sizeof(SystemProcessorPerformanceInformation);

        std::vector<ProcessorTimes> result;
        result.reserve(count);
        for (std::size_t i = 0; i < count; ++i) {
            ProcessorTimes t;
            t.idle = static_cast<std::uint64_t>(buffer[i].IdleTime.QuadPart);
            t.total = static_cast<std::uint64_t>(buffer[i].KernelTime.QuadPart)
                    + static_cast<std::uint64_t>(buffer[i].UserTime.QuadPart);
            result.push_back(t);
        }

        return result;
    }

} // namespace ny::infra::windows::reader
