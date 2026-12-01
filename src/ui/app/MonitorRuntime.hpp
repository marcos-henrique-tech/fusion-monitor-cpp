#pragma once
/**
 * @file MonitorRuntime.hpp
 * @author Marcos Henrique
 * @date 29/11/2026
 * @brief Núcleo do processo: coleta de hardware, detecção de jogo, captura de
 *        FPS/frametime e publicação no MetricsHub, independente de qualquer janela.
 *
 * Vive enquanto o processo vive (é criado pelo AppShell em main.cpp). A janela
 * principal é só uma visão opcional que se conecta aos sinais daqui; fechá-la ou
 * nunca abri-la (modo --background/--headless) não interrompe a captura. O overlay
 * também pertence ao runtime e continua obedecendo às próprias configurações.
 */
#ifndef NY_FUSION_MONITOR_MONITOR_RUNTIME_HPP
#define NY_FUSION_MONITOR_MONITOR_RUNTIME_HPP

#include <memory>

#include <QObject>

namespace ny::application::services {
class MetricsHub;
}

namespace ny::ui::viewmodels {
class DashboardViewModel;
}

namespace ny::ui::services {
class OverlayRuntimeController;
}

namespace ny::ui::qt {
class OverlayWindow;
}

namespace ny::ui::app {

class MonitorRuntime final : public QObject {
    Q_OBJECT

public:
    explicit MonitorRuntime(QObject* parent = nullptr);
    ~MonitorRuntime() override;

    MonitorRuntime(const MonitorRuntime&) = delete;
    MonitorRuntime& operator=(const MonitorRuntime&) = delete;

    /// Coleta de hardware (1 Hz) e dados formatados para as visões.
    [[nodiscard]] ny::ui::viewmodels::DashboardViewModel& dashboard() const;
    /// Detecção de jogo + FPS/frametime/API + estado do overlay.
    [[nodiscard]] ny::ui::services::OverlayRuntimeController& capture() const;
    /// Snapshot agregado (hardware + frame) para consumidores fora da UI.
    [[nodiscard]] std::shared_ptr<ny::application::services::MetricsHub> metricsHub() const;

    /// Relê as configurações do overlay (após o diálogo de configuração).
    void reloadOverlaySettings();

    /// Intervalo de amostragem global (ms): coleta de hardware, leitura de FPS/frametime
    /// e publicação de snapshots. Só aceita valores de sampling::kAllowedIntervalsMs.
    /// Retorna false (sem alterar nada) para valores inválidos.
    bool setSampleIntervalMs(int intervalMs);
    [[nodiscard]] int sampleIntervalMs() const { return m_sampleIntervalMs; }

signals:
    void hardwareUpdated();        ///< nova leitura de hardware (≈1 Hz)
    void captureStateChanged();    ///< estado de jogo/overlay/captura mudou
    void frameMetricsUpdated();    ///< nova amostra de frame, já publicada no hub
    void sampleIntervalChanged(int intervalMs);

private:
    void onHardwareUpdated();
    void publishFrameMetrics();

    int m_sampleIntervalMs;

    // Destruição em ordem explícita no destrutor (captura → hardware → overlay).
    std::unique_ptr<ny::ui::viewmodels::DashboardViewModel>       m_dashboard;
    std::unique_ptr<ny::ui::services::OverlayRuntimeController>   m_capture;
    std::unique_ptr<ny::ui::qt::OverlayWindow>                    m_overlay;
};

} // namespace ny::ui::app

#endif // NY_FUSION_MONITOR_MONITOR_RUNTIME_HPP