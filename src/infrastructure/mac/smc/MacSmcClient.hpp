// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
/**
 * @file MacSmcClient.hpp
 * @brief Leitura userspace do AppleSMC (VirtualSMC/FakeSMC no Hackintosh).
 *        Sem kext próprio, sem sudo e sem desativar o SIP.
 */
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace ny::infra::mac::smc {

    struct SmcValue {
        std::string key;
        std::string type;
        std::vector<std::uint8_t> bytes;
        std::optional<double> asNumber;
    };

    class MacSmcClient {
    public:
        MacSmcClient();
        ~MacSmcClient();

        MacSmcClient(const MacSmcClient&) = delete;
        MacSmcClient& operator=(const MacSmcClient&) = delete;

        [[nodiscard]] bool isOpen() const noexcept;
        [[nodiscard]] const std::string& status() const noexcept { return m_status; }

        /// Fecha e reabre o IOConnect (ex.: depois de sleep/wake).
        void reopen();
        /// Reabre todos os clientes vivos deste processo.
        static void reopenAll();

        /// Lê uma chave de 4 caracteres (ex.: "TC0P"). Converte tipos comuns (sp78, fpe2, flt, ui*).
        std::optional<SmcValue> read(const char* key) const;

        std::optional<double> readNumber(const char* key) const;

        /// Enumera chaves via #KEY (pode ser lento na primeira vez; o resultado é cacheado).
        const std::vector<std::string>& listKeys() const;

    private:
        void openUnlocked();
        void closeUnlocked();
        void registerInstance();
        void unregisterInstance();

        bool m_open{false};
        std::string m_status;
        mutable void* m_conn{nullptr}; // io_connect_t
        mutable std::vector<std::string> m_keys;
        mutable bool m_keysLoaded{false};
        mutable std::recursive_mutex m_mu;
    };

} // namespace ny::infra::mac::smc
