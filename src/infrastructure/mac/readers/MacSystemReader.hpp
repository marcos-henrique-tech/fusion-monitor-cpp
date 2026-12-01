// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
/**
 * @file MacSystemReader.hpp
 * @brief Helpers sysctl / Mach usados pelos sensores macOS.
 */
#include <cstdint>
#include <string>

namespace ny::infra::mac::reader {

    std::string readSysctlString(const char* key);
    int readSysctlInt(const char* key);
    std::uint64_t readSysctlU64(const char* key);

} // namespace ny::infra::mac::reader
