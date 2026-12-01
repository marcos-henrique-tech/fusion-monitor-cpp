// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
#include "MacCpuTemperatureSensor.hpp"

#include <IOKit/IOKitLib.h>
#include <CoreFoundation/CoreFoundation.h>

#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <numeric>
#include <chrono>
#include <mutex>

namespace ny::infra::mac::sensor {
namespace {

    bool plausibleTemp(double t) {
        return std::isfinite(t) && t > 1.0 && t < 120.0;
    }

    const char* kPackageKeys[] = {
        "TC0P", "TC0D", "TC0E", "TC0F", "TC0C", "TC0H", "TC0c", "TC0d",
        "Ts0S", "Ts0P", "AC0C"
    };


    // SMCSuperIO neste sistema aparece no IORegistry como !registered/!matched,
    // então IOServiceGetMatchingService() retorna 0. Percorremos o plano IOService
    // no máximo a cada 60 s e reutilizamos o nó.
    std::mutex g_superIoMu;
    io_registry_entry_t g_superIo{0};
    std::chrono::steady_clock::time_point g_superIoAt{};
    constexpr auto kSuperIoTtl = std::chrono::seconds(60);

    io_registry_entry_t walkForSuperIo() {
        io_iterator_t it = 0;
        if (IORegistryCreateIterator(kIOMainPortDefault, kIOServicePlane,
                                     kIORegistryIterateRecursively, &it) != KERN_SUCCESS) {
            return 0;
        }
        io_registry_entry_t found = 0;
        io_registry_entry_t entry = 0;
        while ((entry = IOIteratorNext(it)) != 0) {
            io_name_t name{};
            io_name_t cls{};
            IORegistryEntryGetName(entry, name);
            IOObjectGetClass(entry, cls);
            if (std::strcmp(name, "SMCSuperIO") == 0 || std::strcmp(cls, "SMCSuperIO") == 0) {
                found = entry;   // caller / cache releases
                break;
            }
            IOObjectRelease(entry);
        }
        IOObjectRelease(it);
        return found;
    }

    io_registry_entry_t cachedSuperIo(bool forceRefresh) {
        std::lock_guard<std::mutex> lock(g_superIoMu);
        const auto now = std::chrono::steady_clock::now();
        const bool fresh = g_superIo != 0
            && !forceRefresh
            && g_superIoAt.time_since_epoch().count() != 0
            && (now - g_superIoAt) < kSuperIoTtl;
        if (fresh) {
            IOObjectRetain(g_superIo);
            return g_superIo;
        }
        if (g_superIo) {
            IOObjectRelease(g_superIo);
            g_superIo = 0;
        }
        g_superIo = walkForSuperIo();
        g_superIoAt = now;
        if (g_superIo) {
            IOObjectRetain(g_superIo); // uma ref para o cache, outra para o chamador
        }
        return g_superIo;
    }

    void appendSuperIoFans(std::vector<ny::domain::hardware::FanReading>& fans, bool forceRefresh) {
        // Com fãs SMC já preenchidos, só reconsulta o Super I/O quando o cache expirou.
        if (!fans.empty() && !forceRefresh) {
            std::lock_guard<std::mutex> lock(g_superIoMu);
            const auto now = std::chrono::steady_clock::now();
            const bool fresh = g_superIoAt.time_since_epoch().count() != 0
                && (now - g_superIoAt) < kSuperIoTtl;
            if (fresh || g_superIoAt.time_since_epoch().count() == 0) {
                // Primeira vez com fãs SMC: marca o TTL para não caminhar já,
                // e só revisita após 60 s.
                if (g_superIoAt.time_since_epoch().count() == 0) {
                    g_superIoAt = now;
                }
                return;
            }
            forceRefresh = true;
        }
        io_registry_entry_t service = cachedSuperIo(forceRefresh);
        if (!service) {
            return;
        }
        CFMutableDictionaryRef props = nullptr;
        if (IORegistryEntryCreateCFProperties(service, &props, kCFAllocatorDefault, 0) != KERN_SUCCESS || !props) {
            IOObjectRelease(service);
            return;
        }
        auto sensors = CFDictionaryGetValue(props, CFSTR("Sensors"));
        if (sensors && CFGetTypeID(sensors) == CFDictionaryGetTypeID()) {
            const auto dict = static_cast<CFDictionaryRef>(sensors);
            const char* names[] = {"CPUFAN", "SYSFAN", "AUXFAN0", "AUXFAN1", "AUXFAN2", "AUXFAN3"};
            const char* labels[] = {"CPU Fan", "System Fan", "AUX Fan 0", "AUX Fan 1", "AUX Fan 2", "AUX Fan 3"};
            for (int i = 0; i < 6; ++i) {
                CFStringRef key = CFStringCreateWithCString(kCFAllocatorDefault, names[i], kCFStringEncodingUTF8);
                if (!key) continue;
                CFTypeRef val = CFDictionaryGetValue(dict, key);
                CFRelease(key);
                if (!val) continue;
                std::uint32_t rpm = 0;
                if (CFGetTypeID(val) == CFNumberGetTypeID()) {
                    double d = 0;
                    CFNumberGetValue(static_cast<CFNumberRef>(val), kCFNumberDoubleType, &d);
                    if (d >= 1.0) rpm = static_cast<std::uint32_t>(d);
                }
                if (rpm == 0) continue;
                // Evita duplicar se o SMC IOConnect já trouxe a mesma fan.
                bool exists = false;
                for (const auto& f : fans) {
                    const auto lo = (f.rpm > 80) ? (f.rpm - 80) : 0u;
                    if (f.rpm == rpm || (rpm >= lo && rpm <= f.rpm + 80)) { exists = true; break; }
                }
                if (exists) continue;
                ny::domain::hardware::FanReading fan;
                fan.name = labels[i];
                fan.rpm = rpm;
                fans.push_back(std::move(fan));
            }
        }
        CFRelease(props);
        IOObjectRelease(service);
    }

} // namespace

    MacCpuTemperatureSensor::MacCpuTemperatureSensor(std::shared_ptr<ny::infra::mac::smc::MacSmcClient> smc)
        : m_smc(std::move(smc)) {
        if (!m_smc || !m_smc->isOpen()) {
            m_source = m_smc ? m_smc->status() : "SMC indisponível";
        }
    }

    void MacCpuTemperatureSensor::update() {
        m_average = 0.0;
        m_cores.clear();
        m_fans.clear();
        m_packagePower.reset();
        if (!m_smc || !m_smc->isOpen()) {
            appendSuperIoFans(m_fans, false);
            if (!m_fans.empty()) {
                m_source = "SMC Super I/O (fãs); AppleSMC indisponível em userspace";
            } else {
                m_source = m_smc ? m_smc->status() : "SMC indisponível";
            }
            return;
        }

        // Temperaturas por núcleo: TC0C..TC9C, TCA, TCB... e variantes TC0c (VirtualSMC/SMCProcessor).
        for (int i = 0; i < 16; ++i) {
            char key[5] = {};
            if (i < 10) {
                std::snprintf(key, sizeof(key), "TC%dC", i);
            } else {
                std::snprintf(key, sizeof(key), "TC%cC", 'A' + (i - 10));
            }
            auto v = m_smc->readNumber(key);
            if (!v) {
                if (i < 10) {
                    std::snprintf(key, sizeof(key), "TC%dc", i);
                    v = m_smc->readNumber(key);
                }
            }
            if (v && plausibleTemp(*v)) {
                m_cores.push_back(*v);
            }
        }

        std::optional<double> pkg;
        for (const char* key : kPackageKeys) {
            const auto v = m_smc->readNumber(key);
            if (v && plausibleTemp(*v)) {
                pkg = *v;
                break;
            }
        }
        if (!pkg && !m_cores.empty()) {
            pkg = std::accumulate(m_cores.begin(), m_cores.end(), 0.0) / static_cast<double>(m_cores.size());
        }
        if (pkg) {
            m_average = *pkg;
        }

        // Consumo do pacote (quando o VirtualSMC/SMCProcessor expõe).
        for (const char* key : {"PCPT", "PCPR", "PCTR", "PCEC", "PC3C", "PSTR", "PCPC", "PC0C", "PC0R"}) {
            const auto v = m_smc->readNumber(key);
            if (v && std::isfinite(*v) && *v > 0.5 && *v < 500.0) {
                m_packagePower = *v;
                break;
            }
        }

        // Fans Super I/O (SMCSuperIO) ou VirtualSMC: FNum + F0Ac, F1Ac...
        int fanCount = 0;
        if (const auto n = m_smc->readNumber("FNum")) {
            fanCount = static_cast<int>(*n);
        }
        if (fanCount < 0 || fanCount > 16) {
            fanCount = 0;
        }
        if (fanCount == 0) {
            // tenta as primeiras 8 mesmo sem FNum
            fanCount = 8;
        }
        for (int i = 0; i < fanCount; ++i) {
            char key[5] = {};
            std::snprintf(key, sizeof(key), "F%dAc", i);
            const auto rpm = m_smc->readNumber(key);
            if (!rpm || !std::isfinite(*rpm) || *rpm < 1.0) {
                continue;
            }
            ny::domain::hardware::FanReading fan;
            char idKey[5] = {};
            std::snprintf(idKey, sizeof(idKey), "F%dID", i);
            if (const auto id = m_smc->read(idKey); id && id->bytes.size() >= 4) {
                // F*ID costuma ser um identificador ASCII após 2 bytes de tipo
                std::string name;
                const auto start = (id->bytes.size() > 4) ? 4u : 0u;
                for (std::size_t k = start; k < id->bytes.size(); ++k) {
                    const char c = static_cast<char>(id->bytes[k]);
                    if (c >= 32 && c < 127) {
                        name.push_back(c);
                    }
                }
                while (!name.empty() && name.back() == ' ') {
                    name.pop_back();
                }
                fan.name = name.empty() ? ("Fan " + std::to_string(i)) : name;
            } else {
                fan.name = "Fan " + std::to_string(i);
            }
            fan.rpm = static_cast<std::uint32_t>(*rpm);
            m_fans.push_back(std::move(fan));
        }

        appendSuperIoFans(m_fans, false);

        if (m_average > 0.0 && !m_fans.empty()) {
            m_source = "SMC + Super I/O (IORegistry)";
        } else if (m_average > 0.0) {
            m_source = "SMC (AppleSMC/VirtualSMC)";
        } else if (!m_fans.empty()) {
            m_source = "SMC Super I/O (fãs); temperatura da CPU indisponível em userspace neste sistema";
        } else {
            m_source = "SMC userspace sem chaves de temperatura (IOConnect recusado); Super I/O sem fãs";
        }
    }

    double MacCpuTemperatureSensor::readAverageTemperatureCelsius() const {
        return m_average;
    }

    std::vector<double> MacCpuTemperatureSensor::readPerCoreTemperatureCelsius() const {
        return m_cores;
    }

    std::string MacCpuTemperatureSensor::source() const {
        return m_source;
    }

} // namespace ny::infra::mac::sensor
