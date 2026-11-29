/**
 * @file LinuxRaplPowerReader.cpp
 * @author Marcos Henrique
 * @date 29/11/2026
 */
#include "LinuxRaplPowerReader.hpp"

#include <fstream>
#include <string>
#include <system_error>

namespace ny::infra::linux::reader {

    namespace {
        std::optional<double> readMicroJoules(const std::filesystem::path& file) {
            std::ifstream in(file);
            if (!in) {
                return std::nullopt;
            }
            unsigned long long value = 0;
            in >> value;
            if (!in) {
                return std::nullopt;
            }
            return static_cast<double>(value);
        }
    } // namespace

    LinuxRaplPowerReader::LinuxRaplPowerReader() {
        const std::filesystem::path root{"/sys/class/powercap"};
        std::error_code ec;
        if (!std::filesystem::exists(root, ec)) {
            return;
        }

        for (const auto& entry : std::filesystem::directory_iterator(root, ec)) {
            const std::string name = entry.path().filename().string();
            // Apenas domínios de pacote: "intel-rapl:0", "intel-rapl:1" (não "intel-rapl:0:0")
            const std::string prefix = "intel-rapl:";
            if (name.rfind(prefix, 0) != 0 || name.find(':', prefix.size()) != std::string::npos) {
                continue;
            }

            Domain domain;
            domain.energyFile = entry.path() / "energy_uj";
            const auto range = readMicroJoules(entry.path() / "max_energy_range_uj");
            domain.meter.setWrapRange(range.value_or(0.0) / 1'000'000.0);
            m_domains.push_back(std::move(domain));
        }
    }

    std::optional<double> LinuxRaplPowerReader::readPackageWatts() {
        if (m_domains.empty()) {
            return std::nullopt;
        }

        double total = 0.0;
        bool any = false;
        for (auto& domain : m_domains) {
            const auto microJoules = readMicroJoules(domain.energyFile); // requer root
            if (!microJoules.has_value()) {
                continue;
            }
            if (const auto watts = domain.meter.update(*microJoules / 1'000'000.0); watts.has_value()) {
                total += *watts;
                any = true;
            }
        }

        return any ? std::optional<double>(total) : std::nullopt;
    }

} // namespace ny::infra::linux::reader
