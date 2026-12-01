// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
#include "MacGPUProvider.hpp"

#include <IOKit/IOKitLib.h>
#include <CoreFoundation/CoreFoundation.h>

#include <cmath>
#include <string>

namespace ny::infra::mac {
namespace {


    std::string cfToString(CFTypeRef ref) {
        if (!ref) {
            return {};
        }
        if (CFGetTypeID(ref) == CFStringGetTypeID()) {
            char buf[256] = {};
            if (CFStringGetCString(static_cast<CFStringRef>(ref), buf, sizeof(buf), kCFStringEncodingUTF8)) {
                return std::string(buf);
            }
        }
        if (CFGetTypeID(ref) == CFDataGetTypeID()) {
            const auto data = static_cast<CFDataRef>(ref);
            const auto n = CFDataGetLength(data);
            const auto* p = CFDataGetBytePtr(data);
            if (p && n > 0) {
                std::string s(reinterpret_cast<const char*>(p), static_cast<std::size_t>(n));
                while (!s.empty() && (s.back() == '\0' || s.back() == ' ')) {
                    s.pop_back();
                }
                return s;
            }
        }
        return {};
    }

    std::optional<double> cfToNumber(CFTypeRef ref) {
        if (!ref) {
            return std::nullopt;
        }
        if (CFGetTypeID(ref) == CFNumberGetTypeID()) {
            double d = 0;
            if (CFNumberGetValue(static_cast<CFNumberRef>(ref), kCFNumberDoubleType, &d)) {
                return d;
            }
        }
        return std::nullopt;
    }

    std::optional<double> dictNumber(CFDictionaryRef dict, const char* key) {
        if (!dict || !key) {
            return std::nullopt;
        }
        CFStringRef ck = CFStringCreateWithCString(kCFAllocatorDefault, key, kCFStringEncodingUTF8);
        if (!ck) {
            return std::nullopt;
        }
        const auto ref = CFDictionaryGetValue(dict, ck);
        CFRelease(ck);
        return cfToNumber(ref);
    }

    std::string searchParentString(io_registry_entry_t entry, const char* key) {
        CFStringRef ck = CFStringCreateWithCString(kCFAllocatorDefault, key, kCFStringEncodingUTF8);
        if (!ck) {
            return {};
        }
        CFTypeRef ref = IORegistryEntrySearchCFProperty(
            entry, kIOServicePlane, ck, kCFAllocatorDefault,
            kIORegistryIterateRecursively | kIORegistryIterateParents);
        CFRelease(ck);
        if (!ref) {
            return {};
        }
        std::string s = cfToString(ref);
        CFRelease(ref);
        return s;
    }

    std::optional<double> searchParentNumber(io_registry_entry_t entry, const char* key) {
        CFStringRef ck = CFStringCreateWithCString(kCFAllocatorDefault, key, kCFStringEncodingUTF8);
        if (!ck) {
            return std::nullopt;
        }
        CFTypeRef ref = IORegistryEntrySearchCFProperty(
            entry, kIOServicePlane, ck, kCFAllocatorDefault,
            kIORegistryIterateRecursively | kIORegistryIterateParents);
        CFRelease(ck);
        if (!ref) {
            return std::nullopt;
        }
        auto n = cfToNumber(ref);
        CFRelease(ref);
        return n;
    }

    void inferVendorModel(const std::string& ioClass, std::string& vendor, std::string& model) {
        if (ioClass.find("AMD") != std::string::npos || ioClass.find("Radeon") != std::string::npos
            || ioClass.find("Navi") != std::string::npos) {
            vendor = "AMD";
        } else if (ioClass.find("Intel") != std::string::npos || ioClass.find("IGAccel") != std::string::npos) {
            vendor = "Intel";
        } else if (ioClass.find("NVDA") != std::string::npos || ioClass.find("GeForce") != std::string::npos
                   || ioClass.find("NV") != std::string::npos) {
            vendor = "NVIDIA";
        }
        if (model.empty() && !ioClass.empty()) {
            model = ioClass;
        }
    }

} // namespace

    MacGPUProvider::MacGPUProvider(std::shared_ptr<ny::infra::mac::smc::MacSmcClient> smc)
        : m_smc(std::move(smc)) {}

    ny::domain::hardware::GPUInfo MacGPUProvider::collect() {
        using ny::domain::hardware::GPUInfo;
        GPUInfo info{};

        io_iterator_t it = 0;
        if (IOServiceGetMatchingServices(kIOMainPortDefault, IOServiceMatching("IOAccelerator"), &it) != KERN_SUCCESS) {
            info.vendor = m_cachedVendor;
            info.model = m_cachedModel.empty() ? "n/d" : m_cachedModel;
            return info;
        }

        io_service_t service = 0;
        bool filled = false;
        int bestScore = -1;
        GPUInfo best{};
        while ((service = IOIteratorNext(it)) != 0) {
            CFMutableDictionaryRef props = nullptr;
            if (IORegistryEntryCreateCFProperties(service, &props, kCFAllocatorDefault, 0) != KERN_SUCCESS || !props) {
                IOObjectRelease(service);
                continue;
            }

            io_name_t className{};
            IOObjectGetClass(service, className);
            const std::string ioClass = className;

            auto statsRef = CFDictionaryGetValue(props, CFSTR("PerformanceStatistics"));
            CFDictionaryRef stats = nullptr;
            if (statsRef && CFGetTypeID(statsRef) == CFDictionaryGetTypeID()) {
                stats = static_cast<CFDictionaryRef>(statsRef);
            }
            // Preferir o acelerador que realmente publica estatísticas.
            if (!stats && filled) {
                CFRelease(props);
                IOObjectRelease(service);
                continue;
            }

            if (m_cachedVendor.empty() || m_cachedModel.empty()) {
                inferVendorModel(ioClass, m_cachedVendor, m_cachedModel);
                const auto modelProp = searchParentString(service, "model");
                if (!modelProp.empty() && modelProp.find("0x") != 0) {
                    m_cachedModel = modelProp;
                } else if (m_cachedModel.empty() || m_cachedModel == ioClass) {
                    // IOClass tipo AMDRadeonX6000_AMDNavi10GraphicsAccelerator → nome legível
                    if (ioClass.find("Navi10") != std::string::npos) {
                        m_cachedModel = "AMD Radeon RX 5700 XT";
                    } else if (ioClass.find("Navi") != std::string::npos || ioClass.find("Radeon") != std::string::npos) {
                        m_cachedModel = ioClass;
                    }
                }
                if (const auto ver = searchParentString(service, "CFBundleVersion"); !ver.empty()) {
                    m_cachedDriver = ver;
                } else if (const auto bid = cfToString(CFDictionaryGetValue(props, CFSTR("CFBundleIdentifier")));
                           !bid.empty()) {
                    m_cachedDriver = bid;
                }
            }

            if (m_cachedTotalBytes == 0) {
                if (const auto mb = searchParentNumber(service, "VRAM,totalMB")) {
                    m_cachedTotalBytes = static_cast<std::uint64_t>(*mb) * 1024ull * 1024ull;
                }
            }

            GPUInfo candidate = info;
            candidate.vendor = m_cachedVendor.empty() ? "AMD" : m_cachedVendor;
            candidate.model = m_cachedModel.empty() ? ioClass : m_cachedModel;
            candidate.driverVersion = m_cachedDriver;

            if (stats) {
                const auto util = dictNumber(stats, "Device Utilization %");
                const auto act = dictNumber(stats, "GPU Activity(%)");
                if (util) {
                    candidate.utilizationPercent = static_cast<float>(*util);
                } else if (act) {
                    candidate.utilizationPercent = static_cast<float>(*act);
                }
                if (const auto t = dictNumber(stats, "Temperature(C)")) {
                    candidate.temperatureCelsius = static_cast<float>(*t);
                }
                if (const auto mhz = dictNumber(stats, "Core Clock(MHz)")) {
                    candidate.frequencyMHz = static_cast<std::uint32_t>(*mhz);
                }
                if (const auto w = dictNumber(stats, "Total Power(W)")) {
                    candidate.powerWatts = static_cast<float>(*w);
                }
                if (const auto rpm = dictNumber(stats, "Fan Speed(RPM)")) {
                    if (*rpm > 0) {
                        candidate.fanRpm = static_cast<std::uint32_t>(*rpm);
                    }
                }

                const auto used = dictNumber(stats, "inUseVidMemoryBytes");
                const auto freeB = dictNumber(stats, "vramFreeBytes");
                const auto gart = dictNumber(stats, "gartSizeBytes");
                if (m_cachedTotalBytes == 0) {
                    if (freeB && used && (*freeB + *used) > 1024.0 * 1024.0) {
                        m_cachedTotalBytes = static_cast<std::uint64_t>(*freeB + *used);
                    } else if (gart && *gart > 0) {
                        m_cachedTotalBytes = static_cast<std::uint64_t>(*gart);
                    }
                }
                if (used && *used >= 0) {
                    const auto ub = static_cast<std::uint64_t>(*used);
                    candidate.vramUsedMB = ub / (1024ull * 1024ull);
                    candidate.vramUsedGB = ub / (1024ull * 1024ull * 1024ull);
                }
            }

            int score = 0;
            if (stats) score += 10;
            if (candidate.temperatureCelsius.has_value()) score += 5;
            if (candidate.fanRpm.has_value()) score += 4;
            if (candidate.powerWatts.has_value()) score += 3;
            if (candidate.frequencyMHz.has_value()) score += 2;
            if (ioClass.find("AMDRadeon") != std::string::npos || ioClass.find("Navi") != std::string::npos) {
                score += 8;
            }
            if (score > bestScore) {
                bestScore = score;
                best = candidate;
                filled = true;
            }

            CFRelease(props);
            IOObjectRelease(service);
        }
        IOObjectRelease(it);
        if (filled) {
            info = best;
        }

        if (m_cachedTotalBytes > 0) {
            info.vramTotalBytes = m_cachedTotalBytes;
            info.vramTotalMB = static_cast<std::uint32_t>(m_cachedTotalBytes / (1024ull * 1024ull));
            info.vramTotalGB = static_cast<std::uint32_t>(m_cachedTotalBytes / (1024ull * 1024ull * 1024ull));
        }

        // Fallback SMC (SMCRadeonSensors no Hackintosh) se o IORegistry não trouxe temperatura.
        if (!info.temperatureCelsius && m_smc && m_smc->isOpen()) {
            for (const char* key : {"TGDD", "TG0D", "TG0P", "TG0T", "TGD0", "TG0H"}) {
                if (const auto t = m_smc->readNumber(key)) {
                    if (std::isfinite(*t) && *t > 1.0 && *t < 120.0) {
                        info.temperatureCelsius = static_cast<float>(*t);
                        break;
                    }
                }
            }
        }

        if (info.model.empty()) {
            info.model = "n/d";
        }
        return info;
    }

} // namespace ny::infra::mac
