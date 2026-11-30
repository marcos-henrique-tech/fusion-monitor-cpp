#pragma once
/**
 * @file OverlayRuntimeController.hpp
 * @author Marcos Henrique
 * @date 16/05/2026
 * @brief Orquestra a captura em segundo plano (detecção de jogo + FPS/frametime/API)
 *        e o estado do overlay.
 *
 * A captura NÃO depende do overlay: a detecção de jogo e o FrameMetricsService
 * iniciam junto com o processo. No Windows (PresentMon) a captura é contínua,
 * com alvo = jogo detectado ou automático (janela em primeiro plano). O overlay é
 * só uma forma de exibição, ligada/desligada pelas configurações.
 */
#ifndef NY_FUSION_MONITOR_OVERLAY_RUNTIME_CONTROLLER_HPP
#define NY_FUSION_MONITOR_OVERLAY_RUNTIME_CONTROLLER_HPP

#include <memory>

#include <QObject>
#include <QString>
#include <QTimer>

#include "frame/FrameMetricsInfo.hpp"

namespace ny::ui::services {
class FrameMetricsService;
class GameDetectionService;
}

namespace ny::ui::viewmodels {
class OverlaySettingsViewModel;
}

namespace ny::ui::services {

class OverlayRuntimeController final : public QObject {
    Q_OBJECT

public:
    struct RuntimeState final {
        // ── Controle do overlay ───────────────────────────────────────────────
        bool configuredEnabled{false};
        bool autoEnableOnGameLaunch{false};
        bool gameDetected{false};
        bool overlayActive{false};
        QString detectedGameName;
        QString summaryText;
        QString detailText;             ///< janela principal (inclui API/FPS/frametime)
        QString overlaySubtitle;        ///< overlay: texto estável (sem números que mudam a cada segundo)

        // ── Métricas de frame (do jogo detectado) ─────────────────────────────
        float   fps{0.0f};
        float   frameTimeMs{0.0f};
        float   frameTimeP99Ms{0.0f};
        QString graphicsApi;
        bool    fpsHookActive{false};   ///< true = captura ativa (hook LD_PRELOAD ou PresentMon/ETW)
        QString fpsHookPath;            ///< caminho do libny_fps_hook.so (vazio fora do Linux)
        QString fpsStatusText;          ///< motivo quando a captura de FPS está indisponível
        QString frameProcessName;       ///< processo medido (jogo ou alvo automático)
    };

    explicit OverlayRuntimeController(QObject* parent = nullptr);
    ~OverlayRuntimeController() override;

    void reloadSettings();
    void setGpuUsagePercent(float percent);
    /// Intervalo de amostragem do FPS/frametime (ms).
    void setSampleIntervalMs(int intervalMs);
    [[nodiscard]] RuntimeState currentState() const;

    /// Métricas de frame no formato de domínio (para o MetricsSnapshot / modo em segundo plano).
    [[nodiscard]] ny::domain::frame::FrameMetricsInfo frameMetricsInfo() const;

signals:
    void stateChanged();
    /// Emitido a cada atualização das métricas de frame (≈1 Hz), mesmo com overlay desligado.
    void frameMetricsUpdated();

private:
    void updateFromSettings();
    void recomputeState();
    void updateCaptureTarget(const QString& reason);

    /// Histerese: o overlay automático só some após este tempo sem jogo detectado,
    /// evitando liga/desliga quando o processo em primeiro plano oscila.
    static constexpr int kGameLostHoldMs = 5000;
    QTimer m_gameLostTimer;
    bool   m_gameHeld{false};
    bool   m_backgroundCapture{false};   ///< true = backend de plataforma (captura contínua)

    std::unique_ptr<ny::ui::viewmodels::OverlaySettingsViewModel> m_settings;
    std::unique_ptr<GameDetectionService>   m_gameDetectionService;
    std::unique_ptr<FrameMetricsService>    m_frameMetricsService;
    RuntimeState m_state;
};

} // namespace ny::ui::services

#endif // NY_FUSION_MONITOR_OVERLAY_RUNTIME_CONTROLLER_HPP

