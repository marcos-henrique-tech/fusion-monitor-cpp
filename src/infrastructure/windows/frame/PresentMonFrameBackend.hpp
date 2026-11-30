#pragma once
/**
 * @file PresentMonFrameBackend.hpp
 * @author Marcos Henrique
 * @date 29/11/2026
 * @brief FPS / frametime / API gráfica no Windows via Intel PresentMon (PresentData).
 *
 * Usa a biblioteca PresentData do PresentMon (MIT) EM PROCESSO: abre uma sessão ETW
 * realtime própria ("NyFusionMonitor_PresentMon") com os providers DXGI, D3D9,
 * DxgKrnl, Win32k e DWM. NÃO usa nem instala o PresentMonService.
 *
 * Privilégio: sessões ETW exigem administrador OU membro do grupo
 * "Usuários de log de desempenho" (Performance Log Users). Sem isso, start()
 * retorna false com state() == AccessDenied e os valores ficam vazios.
 */
#ifndef NY_FUSION_MONITOR_PRESENTMONFRAMEBACKEND_HPP
#define NY_FUSION_MONITOR_PRESENTMONFRAMEBACKEND_HPP

#include "common/frame/IFrameMetricsBackend.hpp"

#include <memory>

namespace ny::infra::windows::frame {

class PresentMonFrameBackend final : public ny::infra::common::frame::IFrameMetricsBackend {
public:
    PresentMonFrameBackend();
    ~PresentMonFrameBackend() override;

    PresentMonFrameBackend(const PresentMonFrameBackend&) = delete;
    PresentMonFrameBackend& operator=(const PresentMonFrameBackend&) = delete;

    bool start() override;
    void stop() override;
    void setTargetProcess(std::uint32_t pid) override;
    void setTargetPolicy(const ny::infra::common::frame::FrameTargetPolicy& policy) override;
    [[nodiscard]] std::optional<ny::infra::common::frame::FrameMetricsSample> sample() override;
    [[nodiscard]] ny::infra::common::frame::FrameBackendState state() const override;
    [[nodiscard]] std::string statusMessage() const override;
    [[nodiscard]] std::string name() const override;

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

} // namespace ny::infra::windows::frame

#endif // NY_FUSION_MONITOR_PRESENTMONFRAMEBACKEND_HPP
