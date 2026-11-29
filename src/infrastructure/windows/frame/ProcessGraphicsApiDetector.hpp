#pragma once
/**
 * @file ProcessGraphicsApiDetector.hpp
 * @author Marcos Henrique
 * @date 29/11/2026
 * @brief Detecta a API gráfica de um processo Windows pelos módulos carregados
 *        (EnumProcessModulesEx) combinados com o runtime visto pelo PresentMon.
 */
#ifndef NY_FUSION_MONITOR_PROCESSGRAPHICSAPIDETECTOR_HPP
#define NY_FUSION_MONITOR_PROCESSGRAPHICSAPIDETECTOR_HPP

#include <cstdint>
#include <string>

namespace ny::infra::windows::frame {

struct GraphicsModules final {
    bool scanned{false};  ///< false = não foi possível ler os módulos (acesso negado etc.)
    bool dxgi{false};
    bool d3d9{false};
    bool d3d10{false};
    bool d3d11{false};
    bool d3d12{false};
    bool vulkan{false};
    bool opengl{false};
    bool opencl{false};
};

/// Runtime do Present_Start (mesma semântica de PresentData::Runtime).
enum class PresentRuntimeHint { Unknown, Dxgi, D3D9, Other };

[[nodiscard]] GraphicsModules scanProcessGraphicsModules(std::uint32_t pid);
[[nodiscard]] std::string describeGraphicsApi(const GraphicsModules& modules, PresentRuntimeHint hint);
[[nodiscard]] std::string processImageName(std::uint32_t pid);

} // namespace ny::infra::windows::frame

#endif // NY_FUSION_MONITOR_PROCESSGRAPHICSAPIDETECTOR_HPP
