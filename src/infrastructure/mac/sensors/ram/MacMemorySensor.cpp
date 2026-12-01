// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
#include "MacMemorySensor.hpp"
#include "mac/readers/MacSystemReader.hpp"

#include <mach/mach.h>
#include <mach/mach_host.h>
#include <mach/vm_statistics.h>

namespace ny::infra::mac::sensor {

    void MacMemorySensor::update() {
        m_total = ny::infra::mac::reader::readSysctlU64("hw.memsize");
        vm_size_t page = 0;
        host_page_size(mach_host_self(), &page);
        if (page == 0) {
            page = 4096;
        }

        vm_statistics64_data_t vm{};
        mach_msg_type_number_t count = HOST_VM_INFO64_COUNT;
        const kern_return_t kr = host_statistics64(
            mach_host_self(), HOST_VM_INFO64, reinterpret_cast<host_info64_t>(&vm), &count);
        if (kr != KERN_SUCCESS) {
            m_free = 0;
            m_used = m_total;
            m_percent = m_total ? 100.0 : 0.0;
            return;
        }

        const auto pages = static_cast<std::uint64_t>(page);
        // Livre "imediato" + especulativo (aproxima o valor que o Activity Monitor trata como disponível).
        m_free = (static_cast<std::uint64_t>(vm.free_count)
                  + static_cast<std::uint64_t>(vm.speculative_count)) * pages;
        if (m_free > m_total) {
            m_free = m_total;
        }
        m_used = m_total - m_free;
        m_percent = m_total ? (100.0 * static_cast<double>(m_used) / static_cast<double>(m_total)) : 0.0;
    }

} // namespace ny::infra::mac::sensor
