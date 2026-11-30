/**
 * @file MonitorRuntime.cpp
 * @author Marcos Henrique
 * @date 29/11/2026
 */
#include "MonitorRuntime.hpp"

#include <QDebug>
#include <QRegularExpression>

#include "SampleInterval.hpp"
#include "qt/OverlayWindow.hpp"
#include "services/MetricsHub.hpp"
#include "services/OverlayRuntimeController.hpp"
#include "viewmodels/DashboardViewModel.hpp"

namespace ny::ui::app {

MonitorRuntime::MonitorRuntime(QObject* parent)
    : QObject(parent)
    , m_sampleIntervalMs(sampling::kDefaultIntervalMs)
    , m_dashboard(std::make_unique<ny::ui::viewmodels::DashboardViewModel>())
    , m_capture(std::make_unique<ny::ui::services::OverlayRuntimeController>())
    , m_overlay(std::make_unique<ny::ui::qt::OverlayWindow>())
{
    connect(m_dashboard.get(), &ny::ui::viewmodels::DashboardViewModel::dashboardUpdated,
            this, &MonitorRuntime::onHardwareUpdated);

    connect(m_capture.get(), &ny::ui::services::OverlayRuntimeController::stateChanged, this, [this]() {
        m_overlay->setRuntimeState(m_capture->currentState());
        emit captureStateChanged();
    });

    // Métricas de frame → snapshot agregado (independe de janela e de overlay).
    connect(m_capture.get(), &ny::ui::services::OverlayRuntimeController::frameMetricsUpdated, this, [this]() {
        publishFrameMetrics();
        emit frameMetricsUpdated();
    });

    m_overlay->setRuntimeState(m_capture->currentState());
    publishFrameMetrics();   // estado inicial
}

MonitorRuntime::~MonitorRuntime() {
    // Parar a captura emite sinais (stateChanged/frameMetricsUpdated) que usam o overlay
    // e este objeto: desconecta antes e destrói em ordem explícita.
    disconnect(m_capture.get(), nullptr, this, nullptr);
    disconnect(m_dashboard.get(), nullptr, this, nullptr);
    m_capture.reset();     // detecção + FrameMetricsService → encerra a sessão ETW
    m_dashboard.reset();   // aguarda a coleta de hardware em andamento
    m_overlay.reset();
}

ny::ui::viewmodels::DashboardViewModel& MonitorRuntime::dashboard() const {
    return *m_dashboard;
}

ny::ui::services::OverlayRuntimeController& MonitorRuntime::capture() const {
    return *m_capture;
}

std::shared_ptr<ny::application::services::MetricsHub> MonitorRuntime::metricsHub() const {
    return m_dashboard->metricsHub();
}

void MonitorRuntime::reloadOverlaySettings() {
    m_capture->reloadSettings();
    m_overlay->reloadSettings();
    m_overlay->setRuntimeState(m_capture->currentState());
}

bool MonitorRuntime::setSampleIntervalMs(const int intervalMs) {
    if (!sampling::isAllowedInterval(intervalMs)) {
        return false;
    }
    if (intervalMs != m_sampleIntervalMs) {
        m_sampleIntervalMs = intervalMs;
        // A coleta de hardware dita a cadência dos snapshots (MetricsHub publica a cada
        // leitura); o FPS é lido no mesmo ritmo para o snapshot sair com dados frescos.
        m_dashboard->setRefreshIntervalMs(intervalMs);
        m_capture->setSampleIntervalMs(intervalMs);
        qInfo().noquote() << "[Runtime] intervalo de amostragem:" << intervalMs << "ms";
        emit sampleIntervalChanged(intervalMs);
    }
    return true;
}

void MonitorRuntime::onHardwareUpdated() {
    const auto& gpus = m_dashboard->gpusData();
    if (!gpus.isEmpty()) {
        // Uso da GPU alimenta a heurística de detecção de jogo ("GPU alta").
        static const QRegularExpression re(QStringLiteral(R"([-+]?\d+(?:[\.,]\d+)?)"));
        const auto match = re.match(gpus.first().usage);
        if (match.hasMatch()) {
            bool ok = false;
            const float gpuUsagePercent = match.captured(0).replace(',', '.').toFloat(&ok);
            if (ok) {
                m_capture->setGpuUsagePercent(gpuUsagePercent);
            }
        }
    }

    m_overlay->updateMetrics(m_dashboard->cpuData(), m_dashboard->memoryData(), gpus);
    emit hardwareUpdated();
}

void MonitorRuntime::publishFrameMetrics() {
    if (const auto hub = m_dashboard->metricsHub()) {
        hub->updateFrameMetrics(m_capture->frameMetricsInfo());
    }
}

} // namespace ny::ui::app