// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * @file PawnIoBackend.hpp
 * @author Marcos Henrique
 * @date 29/11/2026
 *
 * @brief Rota via PawnIO (https://pawnio.eu), driver de kernel universal e
 *        assinado usado pelo LibreHardwareMonitor >= 0.9.5.
 *
 * O app NÃO instala o driver: ele só conversa com \Device\PawnIO se o usuário
 * o tiver instalado (PawnIO_setup.exe). A comunicação é feita exclusivamente
 * pela interface de IOCTL do device (IOCTL_PIO_LOAD_BINARY / IOCTL_PIO_EXECUTE_FN),
 * caso coberto pela exceção da licença do PawnIO para "independent modules".
 *
 * Módulos (blobs assinados do projeto PawnIO.Modules, LGPL-2.1), procurados em
 * %NY_PAWNIO_MODULES_DIR%, <exe>\pawnio\ e <exe>\:
 *   - IntelMSR.bin : leitura de MSR -> temperatura (0x19C/0x1B1/0x1A2) e RAPL (0x606/0x611/0x619)
 *   - LpcIO.bin    : acesso ao Super I/O -> RPM das fans (Nuvoton NCT6779D/NCT5532D e família)
 *
 * Observação: a ACL do device só permite SYSTEM e Administradores, então o
 * app precisa estar elevado (ou, futuramente, um serviço auxiliar).
 */
#pragma once
#ifndef NY_FUSION_MONITOR_PAWNIOBACKEND_HPP
#define NY_FUSION_MONITOR_PAWNIOBACKEND_HPP

#include <cstdint>
#include <filesystem>
#include <initializer_list>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "ICpuLowLevelBackend.hpp"
#include "CpuTopology.hpp"
#include "common/cpu/CpuSensorMath.hpp"

namespace ny::infra::windows::lowlevel {

    /// Um handle para \Device\PawnIO com um módulo carregado.
    class PawnIoModule final {
    public:
        PawnIoModule() = default;
        ~PawnIoModule();
        PawnIoModule(const PawnIoModule&) = delete;
        PawnIoModule& operator=(const PawnIoModule&) = delete;

        /// Abre o device. Retorna o código de erro Win32 (0 = sucesso).
        unsigned long open();
        /// Carrega o blob do módulo. Retorna o código de erro Win32 (0 = sucesso).
        unsigned long load(const std::vector<std::uint8_t>& blob);
        void close();
        [[nodiscard]] bool isOpen() const noexcept;

        std::optional<std::vector<std::uint64_t>> execute(const char* function,
                                                          std::initializer_list<std::uint64_t> input,
                                                          std::size_t outputCount);

    private:
        void* m_handle{ nullptr };
    };

    class PawnIoBackend final : public ICpuLowLevelBackend {
    public:
        PawnIoBackend();
        ~PawnIoBackend() override;

        [[nodiscard]] std::string name() const override { return "PawnIO"; }
        bool probe() override;
        std::optional<CpuLowLevelSample> read() override;
        [[nodiscard]] std::string status() const override { return m_status; }

        /// Versão instalada (registro do desinstalador), ou "" se não instalado.
        static std::string installedVersion();
        /// Relatório passo a passo (device, módulo, MSR). Também escreve no log.
        [[nodiscard]] std::string diagnose();

    private:
        bool initMsr(const std::filesystem::path& moduleDir, std::string& note);
        bool initSuperIo(const std::filesystem::path& moduleDir, std::string& note);

        std::optional<std::uint64_t> readMsr(const LogicalCpuRef& cpu, std::uint32_t msr);
        void readTemperatures(CpuLowLevelSample& sample);
        void readRapl(CpuLowLevelSample& sample);
        void readFans(CpuLowLevelSample& sample);

        std::optional<std::uint8_t> hwmRead(std::uint16_t bankedRegister);

        std::unique_ptr<PawnIoModule> m_msr;
        std::unique_ptr<PawnIoModule> m_lpc;
        void* m_isaMutex{ nullptr };

        CpuTopology m_topology;
        int m_tjMax{ 100 };
        double m_pkgEnergyUnit{ 0.0 };
        double m_dramEnergyUnit{ 0.0 };
        bool m_dramSupported{ true };
        std::vector<ny::infra::common::cpu::EnergyRateMeter> m_pkgMeters;
        std::vector<ny::infra::common::cpu::EnergyRateMeter> m_dramMeters;

        std::uint16_t m_hwmBase{ 0 };
        std::uint16_t m_chipId{ 0 };

        std::string m_status{ "ainda não verificado" };
    };

} // namespace ny::infra::windows::lowlevel

#endif // NY_FUSION_MONITOR_PAWNIOBACKEND_HPP
