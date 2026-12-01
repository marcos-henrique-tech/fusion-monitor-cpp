/**
 * @file LinuxRaplPowerReader.hpp
 * @author Marcos Henrique
 * @date 29/11/2026
 *
 * @brief Consumo da CPU (pacote) via Intel RAPL / powercap:
 *        /sys/class/powercap/intel-rapl:N/energy_uj (soma todos os pacotes).
 *
 * Observação: desde o kernel 5.10 (CVE-2020-8694) energy_uj só pode ser lido
 * pelo root; sem permissão o reader retorna std::nullopt. Em AMD Zen o kernel
 * também expõe o domínio como intel-rapl (driver amd_energy/rapl).
 */
#pragma once

#include <filesystem>
#include <optional>
#include <vector>

#include "common/cpu/CpuSensorMath.hpp"

namespace ny::infra::linux::reader {

    class LinuxRaplPowerReader final {
    public:
        LinuxRaplPowerReader();

        /// Potência média do(s) pacote(s) desde a leitura anterior, em watts.
        [[nodiscard]] std::optional<double> readPackageWatts();

    private:
        struct Domain {
            std::filesystem::path energyFile;
            ny::infra::common::cpu::EnergyRateMeter meter;
        };

        std::vector<Domain> m_domains;
    };

} // namespace ny::infra::linux::reader
