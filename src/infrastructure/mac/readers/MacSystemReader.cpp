// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
#include "MacSystemReader.hpp"

#include <sys/sysctl.h>
#include <vector>

namespace ny::infra::mac::reader {

    std::string readSysctlString(const char* key) {
        size_t size = 0;
        if (sysctlbyname(key, nullptr, &size, nullptr, 0) != 0 || size == 0) {
            return {};
        }
        std::vector<char> buffer(size);
        if (sysctlbyname(key, buffer.data(), &size, nullptr, 0) != 0 || buffer.empty()) {
            return {};
        }
        return std::string(buffer.data());
    }

    int readSysctlInt(const char* key) {
        int value = 0;
        size_t size = sizeof(value);
        if (sysctlbyname(key, &value, &size, nullptr, 0) != 0) {
            return 0;
        }
        return value;
    }

    std::uint64_t readSysctlU64(const char* key) {
        std::uint64_t value = 0;
        size_t size = sizeof(value);
        if (sysctlbyname(key, &value, &size, nullptr, 0) != 0) {
            return 0;
        }
        return value;
    }

} // namespace ny::infra::mac::reader
