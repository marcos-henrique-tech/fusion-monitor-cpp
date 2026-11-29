// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * @file CpuTopology.cpp
 * @author Marcos Henrique
 * @date 29/11/2026
 */
#include "CpuTopology.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace ny::infra::windows::lowlevel {

    namespace {
        std::vector<LogicalCpuRef> enumerate(LOGICAL_PROCESSOR_RELATIONSHIP relation) {
            std::vector<LogicalCpuRef> result;

            DWORD length = 0;
            GetLogicalProcessorInformationEx(relation, nullptr, &length);
            if (length == 0) {
                return result;
            }

            std::vector<std::uint8_t> buffer(length);
            auto* info = reinterpret_cast<SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX*>(buffer.data());
            if (!GetLogicalProcessorInformationEx(relation, info, &length)) {
                return result;
            }

            std::size_t offset = 0;
            while (offset < length) {
                auto* entry = reinterpret_cast<SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX*>(buffer.data() + offset);
                if (entry->Relationship == relation && entry->Processor.GroupCount > 0) {
                    const GROUP_AFFINITY& ga = entry->Processor.GroupMask[0];
                    const std::uint64_t mask = static_cast<std::uint64_t>(ga.Mask);
                    if (mask != 0) {
                        LogicalCpuRef ref;
                        ref.group = ga.Group;
                        ref.mask = mask & (~mask + 1); // bit menos significativo
                        result.push_back(ref);
                    }
                }
                if (entry->Size == 0) {
                    break;
                }
                offset += entry->Size;
            }
            return result;
        }
    } // namespace

    CpuTopology CpuTopology::query() {
        CpuTopology topology;
        topology.physicalCores = enumerate(RelationProcessorCore);
        topology.packages = enumerate(RelationProcessorPackage);
        return topology;
    }

    ScopedThreadAffinity::ScopedThreadAffinity(const LogicalCpuRef& cpu) noexcept {
        GROUP_AFFINITY target{};
        target.Group = cpu.group;
        target.Mask = static_cast<KAFFINITY>(cpu.mask);
        GROUP_AFFINITY previous{};
        if (SetThreadGroupAffinity(GetCurrentThread(), &target, &previous)) {
            m_ok = true;
            m_prevGroup = previous.Group;
            m_prevMask = static_cast<std::uint64_t>(previous.Mask);
        }
    }

    ScopedThreadAffinity::~ScopedThreadAffinity() {
        if (m_ok) {
            GROUP_AFFINITY previous{};
            previous.Group = m_prevGroup;
            previous.Mask = static_cast<KAFFINITY>(m_prevMask);
            SetThreadGroupAffinity(GetCurrentThread(), &previous, nullptr);
        }
    }

} // namespace ny::infra::windows::lowlevel
