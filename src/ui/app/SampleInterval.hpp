#pragma once
/**
 * @file SampleInterval.hpp
 * @author Marcos Henrique
 * @date 30/11/2026
 * @brief Intervalos de amostragem aceitos (coleta de hardware + FPS + publicação).
 *        Fonte única para o runtime, o servidor mobile e a documentação do protocolo.
 */
#ifndef NY_FUSION_MONITOR_SAMPLE_INTERVAL_HPP
#define NY_FUSION_MONITOR_SAMPLE_INTERVAL_HPP

#include <array>

namespace ny::ui::app::sampling {

/// 0,5 s, 0,75 s, 1 s, 1,5 s e 2 s.
inline constexpr std::array<int, 5> kAllowedIntervalsMs{500, 750, 1000, 1500, 2000};
inline constexpr int kDefaultIntervalMs = 1000;

[[nodiscard]] constexpr bool isAllowedInterval(const int intervalMs) {
    for (const int allowed : kAllowedIntervalsMs) {
        if (allowed == intervalMs) {
            return true;
        }
    }
    return false;
}

} // namespace ny::ui::app::sampling

#endif // NY_FUSION_MONITOR_SAMPLE_INTERVAL_HPP