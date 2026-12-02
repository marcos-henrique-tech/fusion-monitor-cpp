// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
/**
 * @file MacFrameMetricsBackend.hpp
 * @brief FPS no macOS via ScreenCaptureKit (sem injeção no jogo).
 *
 * Conta quadros compostos da janela em primeiro plano quando o app é
 * elegível (lista de permitidos / tela cheia / GPU, com denylist).
 * Exige permissão de Gravação da Tela. Limitado à taxa do compositor
 * (normalmente o refresh do monitor); não distingue a API gráfica.
 */
#include "common/frame/IFrameMetricsBackend.hpp"

#include <mutex>
#include <vector>

namespace ny::infra::mac::frame {

class MacFrameMetricsBackend final : public ny::infra::common::frame::IFrameMetricsBackend {
public:
    MacFrameMetricsBackend();
    ~MacFrameMetricsBackend() override;

    bool start() override;
    void stop() override;
    void setTargetProcess(std::uint32_t pid) override;
    void setTargetPolicy(const ny::infra::common::frame::FrameTargetPolicy& policy) override;
    std::optional<ny::infra::common::frame::FrameMetricsSample> sample() override;

    ny::infra::common::frame::FrameBackendState state() const override;
    std::string statusMessage() const override;
    std::string name() const override { return "ScreenCaptureKit"; }

    // Chamado a partir do callback ObjC (fila do stream).
    void onFrame(double timestampSeconds);

    struct Impl; // ObjC state

private:
    void refreshTargetLocked();
    bool isDenied(const std::string& imageName, const std::string& bundleId,
                  const std::string& executablePath = {}) const;
    bool isAllowed(const std::string& imageName, const std::string& bundleId) const;

    mutable std::mutex m_mu;
    ny::infra::common::frame::FrameBackendState m_state{
        ny::infra::common::frame::FrameBackendState::Stopped};
    std::string m_status;
    ny::infra::common::frame::FrameTargetPolicy m_policy;
    std::uint32_t m_requestedPid{0};

    std::uint32_t m_activePid{0};
    std::string m_activeName;
    std::string m_selectionReason;
    std::vector<double> m_frameTs; // segundos, janela recente

    Impl* m_impl{nullptr};
};

} // namespace ny::infra::mac::frame
