#pragma once
/**
 * @file FrameMetricsInfo.hpp
 * @author Marcos Henrique
 * @date 29/11/2026
 * @brief Métricas de frame do jogo/processo em foco (FPS, frametime, API gráfica).
 */
#ifndef NY_FUSION_MONITOR_FRAMEMETRICSINFO_HPP
#define NY_FUSION_MONITOR_FRAMEMETRICSINFO_HPP

#include <cstdint>
#include <optional>
#include <string>

namespace ny::domain::frame {

struct FrameMetricsInfo {
    bool captureActive{false};                 ///< backend coletando (ETW/hook/XCB)
    std::uint32_t processId{0};
    std::string processName;                   ///< executável ou nome do jogo detectado
    std::string graphicsApi;                   ///< "Direct3D 12", "Vulkan", ...
    std::optional<double> fps;
    std::optional<double> frameTimeMs;         ///< média do intervalo entre presents
    std::optional<double> frameTimeP99Ms;      ///< 99º percentil (1% low = 1000 / p99)
    std::string presentMode;                   ///< Windows: modo de apresentação (PresentMon)
    std::string source;                        ///< "PresentMon/ETW", "LD_PRELOAD hook", "XCB Present"
    std::string status;                        ///< motivo quando indisponível (ex.: sem privilégio ETW)
};

} // namespace ny::domain::frame

#endif // NY_FUSION_MONITOR_FRAMEMETRICSINFO_HPP
