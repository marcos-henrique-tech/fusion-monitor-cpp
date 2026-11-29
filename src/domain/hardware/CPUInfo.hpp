#pragma once
/**
 * @file CPUInfo.hpp
 * Created by
 * @author Marcos Henrique
 * @date 14/12/2025
 *
 * @brief
 */
#include <cstdint>
#include <string>
#include <vector>
#include <optional>

namespace ny::domain::hardware {

    struct CPUThreadInfo {
        int threadId;
        double frequencyMHz;
        double usagePercent;
    };

    /// Leitura de uma fan (ex.: "CPU Fan", "System Fan").
    struct FanReading {
        std::string name;
        std::uint32_t rpm{ 0 };
    };

    struct CPUInfo {
        std::string name;
        double temperatureCelsius;                  ///< média/pacote (0 = indisponível)
        double averageFrequencyMHz;
        double usagePercent;
        int coreCount;
        int threadCount;
        std::vector<CPUThreadInfo> threads;
        std::optional<double> powerWatts;           ///< consumo do pacote (RAPL)

        std::optional<double> packageTemperatureCelsius;
        std::vector<double> coreTemperaturesCelsius; ///< por núcleo físico
        std::optional<double> dramPowerWatts;       ///< consumo da memória (RAPL DRAM), quando houver
        std::vector<FanReading> fans;               ///< fans da placa-mãe (Super I/O)
        std::string sensorSource;                   ///< origem dos sensores de baixo nível (diagnóstico)
    };

}