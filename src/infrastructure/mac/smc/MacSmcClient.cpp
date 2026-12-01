// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
#include "MacSmcClient.hpp"

#include <IOKit/IOKitLib.h>

#include <algorithm>
#include <cstring>
#include <cmath>
#include <mutex>
#include <vector>

namespace ny::infra::mac::smc {
namespace {

    std::mutex g_instancesMu;
    std::vector<MacSmcClient*> g_instances;

    constexpr uint32_t kKernelIndexSmc = 2;
    constexpr uint8_t kSmcReadBytes = 5;
    constexpr uint8_t kSmcReadKeyInfo = 9;
    constexpr uint8_t kSmcReadIndex = 8;

    uint32_t fourChar(const char* k) {
        unsigned char b[4] = {' ', ' ', ' ', ' '};
        for (int i = 0; i < 4 && k && k[i]; ++i) {
            b[i] = static_cast<unsigned char>(k[i]);
        }
        return (uint32_t(b[0]) << 24) | (uint32_t(b[1]) << 16) | (uint32_t(b[2]) << 8) | uint32_t(b[3]);
    }

    std::string fourCharToString(uint32_t v) {
        char s[5] = {
            static_cast<char>((v >> 24) & 0xFF),
            static_cast<char>((v >> 16) & 0xFF),
            static_cast<char>((v >> 8) & 0xFF),
            static_cast<char>(v & 0xFF),
            0};
        return std::string(s);
    }

    struct SmcKeyDataVers {
        char major{};
        char minor{};
        char build{};
        char reserved[1]{};
        uint16_t release{};
    };
    struct SmcPLimitData {
        uint16_t version{};
        uint16_t length{};
        uint32_t cpuPLimit{};
        uint32_t gpuPLimit{};
        uint32_t memPLimit{};
    };
    struct SmcKeyInfo {
        uint32_t dataSize{};
        uint32_t dataType{};
        char dataAttributes{};
    };
    // Alinhamento natural (NÃO packed): no x86_64 isto dá exactamente 80 bytes,
    // o tamanho que o AppleSMCClient / VirtualSMC exige. pack(1) dava 74 e o
    // seletor 2 respondia kIOReturnBadArgument (0xe00002c2).
    struct SmcKeyData {
        uint32_t key{};
        SmcKeyDataVers vers{};
        SmcPLimitData pLimitData{};
        SmcKeyInfo keyInfo{};
        char result{};
        char status{};
        char data8{};
        uint32_t data32{};
        unsigned char bytes[32]{};
    };
    static_assert(sizeof(SmcKeyData) == 80, "SMCKeyData_t deve ter 80 bytes (alinhamento natural)");

    bool callSmc(io_connect_t conn, SmcKeyData& inOut) {
        SmcKeyData out{};
        size_t outSize = sizeof(out);
        const kern_return_t kr = IOConnectCallStructMethod(
            conn, kKernelIndexSmc, &inOut, sizeof(inOut), &out, &outSize);
        if (kr != kIOReturnSuccess) {
            return false;
        }
        inOut = out;
        return true;
    }

    std::optional<double> decodeNumber(const std::string& type, const unsigned char* bytes, uint32_t size) {
        if (size == 0 || !bytes) {
            return std::nullopt;
        }
        auto be16 = [&](size_t off = 0) -> uint16_t {
            return (uint16_t(bytes[off]) << 8) | uint16_t(bytes[off + 1]);
        };
        auto be32 = [&](size_t off = 0) -> uint32_t {
            return (uint32_t(bytes[off]) << 24) | (uint32_t(bytes[off + 1]) << 16)
                | (uint32_t(bytes[off + 2]) << 8) | uint32_t(bytes[off + 3]);
        };

        if (type == "sp78" && size >= 2) {
            const int16_t raw = static_cast<int16_t>(be16());
            return static_cast<double>(raw) / 256.0;
        }
        if (type == "sp87" && size >= 2) {
            const int16_t raw = static_cast<int16_t>(be16());
            return static_cast<double>(raw) / 128.0;
        }
        if (type == "fpe2" && size >= 2) {
            return static_cast<double>(be16()) / 4.0;
        }
        if (type == "flt " || type == "flt") {
            if (size >= 4) {
                float f = 0;
                std::memcpy(&f, bytes, 4);
                if (std::isfinite(f)) {
                    return static_cast<double>(f);
                }
            }
            return std::nullopt;
        }
        if ((type == "ui8 " || type == "ui8") && size >= 1) {
            return static_cast<double>(bytes[0]);
        }
        if ((type == "si8 " || type == "si8") && size >= 1) {
            return static_cast<double>(static_cast<int8_t>(bytes[0]));
        }
        if ((type == "ui16" || type == "ui16") && size >= 2) {
            return static_cast<double>(be16());
        }
        if ((type == "si16") && size >= 2) {
            return static_cast<double>(static_cast<int16_t>(be16()));
        }
        if ((type == "ui32") && size >= 4) {
            return static_cast<double>(be32());
        }
        if ((type == "si32") && size >= 4) {
            return static_cast<double>(static_cast<int32_t>(be32()));
        }
        // hex / fp88 etc.: tentativa genérica sp78 se 2 bytes
        if (type.size() >= 2 && type[0] == 's' && type[1] == 'p' && size >= 2) {
            const int fracBits = (type.size() >= 4) ? (type[3] - '0') : 8;
            if (fracBits >= 0 && fracBits <= 15) {
                const int16_t raw = static_cast<int16_t>(be16());
                return static_cast<double>(raw) / static_cast<double>(1 << fracBits);
            }
        }
        return std::nullopt;
    }

} // namespace

    void MacSmcClient::registerInstance() {
        std::lock_guard<std::mutex> lock(g_instancesMu);
        g_instances.push_back(this);
    }

    void MacSmcClient::unregisterInstance() {
        std::lock_guard<std::mutex> lock(g_instancesMu);
        g_instances.erase(std::remove(g_instances.begin(), g_instances.end(), this), g_instances.end());
    }

    void MacSmcClient::openUnlocked() {
        closeUnlocked();
        io_service_t service = IOServiceGetMatchingService(kIOMainPortDefault, IOServiceMatching("AppleSMC"));
        if (!service) {
            m_status = "AppleSMC ausente";
            return;
        }
        io_connect_t conn = 0;
        const kern_return_t kr = IOServiceOpen(service, mach_task_self(), 0, &conn);
        IOObjectRelease(service);
        if (kr != kIOReturnSuccess || !conn) {
            m_status = "IOServiceOpen(AppleSMC) falhou (kr=" + std::to_string(kr) + ")";
            return;
        }
        m_conn = reinterpret_cast<void*>(static_cast<uintptr_t>(conn));
        m_open = true;
        m_keysLoaded = false;
        m_keys.clear();
        m_status = "AppleSMC aberto (VirtualSMC/AppleSMC userspace)";
    }

    void MacSmcClient::closeUnlocked() {
        if (m_open && m_conn) {
            IOServiceClose(static_cast<io_connect_t>(reinterpret_cast<uintptr_t>(m_conn)));
            m_conn = nullptr;
            m_open = false;
        }
    }

    MacSmcClient::MacSmcClient() {
        openUnlocked();
        registerInstance();
    }

    MacSmcClient::~MacSmcClient() {
        unregisterInstance();
        std::lock_guard<std::recursive_mutex> lock(m_mu);
        closeUnlocked();
    }

    bool MacSmcClient::isOpen() const noexcept {
        std::lock_guard<std::recursive_mutex> lock(m_mu);
        return m_open;
    }

    void MacSmcClient::reopen() {
        std::lock_guard<std::recursive_mutex> lock(m_mu);
        openUnlocked();
    }

    void MacSmcClient::reopenAll() {
        std::lock_guard<std::mutex> lock(g_instancesMu);
        for (MacSmcClient* client : g_instances) {
            if (client) {
                client->reopen();
            }
        }
    }

    std::optional<SmcValue> MacSmcClient::read(const char* key) const {
        std::lock_guard<std::recursive_mutex> lock(m_mu);
        if (!m_open || !m_conn || !key) {
            return std::nullopt;
        }
        const auto conn = static_cast<io_connect_t>(reinterpret_cast<uintptr_t>(m_conn));

        SmcKeyData in{};
        in.key = fourChar(key);
        in.data8 = static_cast<char>(kSmcReadKeyInfo);
        if (!callSmc(conn, in) || in.keyInfo.dataSize == 0 || in.keyInfo.dataSize > 32) {
            return std::nullopt;
        }

        SmcKeyData in2{};
        in2.key = fourChar(key);
        in2.keyInfo.dataSize = in.keyInfo.dataSize;
        in2.data8 = static_cast<char>(kSmcReadBytes);
        if (!callSmc(conn, in2)) {
            return std::nullopt;
        }

        SmcValue out;
        out.key = std::string(key, std::min<std::size_t>(4, std::strlen(key)));
        out.type = fourCharToString(in.keyInfo.dataType);
        out.bytes.assign(in2.bytes, in2.bytes + in.keyInfo.dataSize);
        out.asNumber = decodeNumber(out.type, in2.bytes, in.keyInfo.dataSize);
        return out;
    }

    std::optional<double> MacSmcClient::readNumber(const char* key) const {
        const auto v = read(key);
        if (!v) {
            return std::nullopt;
        }
        return v->asNumber;
    }

    const std::vector<std::string>& MacSmcClient::listKeys() const {
        std::lock_guard<std::recursive_mutex> lock(m_mu);
        if (m_keysLoaded) {
            return m_keys;
        }
        m_keysLoaded = true;
        if (!m_open || !m_conn) {
            return m_keys;
        }
        const auto conn = static_cast<io_connect_t>(reinterpret_cast<uintptr_t>(m_conn));
        const auto countVal = readNumber("#KEY");
        if (!countVal || *countVal <= 0 || *countVal > 4096) {
            return m_keys;
        }
        const int count = static_cast<int>(*countVal);
        m_keys.reserve(static_cast<std::size_t>(count));
        for (int i = 0; i < count; ++i) {
            SmcKeyData in{};
            in.data8 = static_cast<char>(kSmcReadIndex);
            in.data32 = static_cast<uint32_t>(i);
            if (!callSmc(conn, in) || in.key == 0) {
                continue;
            }
            m_keys.push_back(fourCharToString(in.key));
        }
        return m_keys;
    }

} // namespace ny::infra::mac::smc
