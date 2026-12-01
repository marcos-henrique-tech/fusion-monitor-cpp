/**
 * @file OverlayRuntimeController.cpp
 * @author Marcos Henrique
 * @date 16/05/2026
 */
#include "OverlayRuntimeController.hpp"

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFileInfo>

#include "FrameMetricsService.hpp"
#include "GameDetectionService.hpp"
#include "viewmodels/OverlaySettingsViewModel.hpp"

namespace ny::ui::services {

/** Retorna o caminho esperado do libny_fps_hook.so ao lado do executável (só Linux). */
static QString hookLibPath() {
#if defined(Q_OS_LINUX)
    const QString dir = QCoreApplication::applicationDirPath();
    const QString path = QDir(dir).filePath(QStringLiteral("libny_fps_hook.so"));
    return path;
#else
    return {};   // Windows: FPS via PresentMon/ETW, sem hook
#endif
}

OverlayRuntimeController::OverlayRuntimeController(QObject* parent)
    : QObject(parent)
    , m_settings(std::make_unique<ny::ui::viewmodels::OverlaySettingsViewModel>())
    , m_gameDetectionService(std::make_unique<GameDetectionService>(this))
    , m_frameMetricsService(std::make_unique<FrameMetricsService>(this))
{
    m_gameLostTimer.setSingleShot(true);
    m_gameLostTimer.setInterval(kGameLostHoldMs);
    connect(&m_gameLostTimer, &QTimer::timeout, this, [this]() {
        m_gameHeld = false;
        recomputeState();
    });

    connect(m_gameDetectionService.get(), &GameDetectionService::detectionChanged,
            this, [this]() { recomputeState(); });

    connect(m_frameMetricsService.get(), &FrameMetricsService::metricsChanged,
            this, [this]() { recomputeState(); });
    connect(m_frameMetricsService.get(), &FrameMetricsService::sampled,
            this, [this]() { emit frameMetricsUpdated(); });

    // ── Captura em segundo plano: começa com o processo, independente do overlay ──
    m_gameDetectionService->start();
    m_backgroundCapture = m_frameMetricsService->hasPlatformBackend();
    if (m_backgroundCapture) {
        m_frameMetricsService->start(0);   // alvo automático até um jogo ser detectado
        qInfo() << "[Overlay] captura de FPS/frametime em segundo plano iniciada (alvo automático)";
    }

    updateFromSettings();
}

OverlayRuntimeController::~OverlayRuntimeController() = default;

void OverlayRuntimeController::reloadSettings() {
    m_settings->load();
    m_frameMetricsService->reloadTargetPolicy();   // listas/limiar de FPS (diálogo de configuração)
    updateFromSettings();
}

void OverlayRuntimeController::setGpuUsagePercent(const float percent) {
    m_gameDetectionService->setGpuUsagePercent(percent);
}

void OverlayRuntimeController::setSampleIntervalMs(const int intervalMs) {
    m_frameMetricsService->setSampleIntervalMs(intervalMs);
}

OverlayRuntimeController::RuntimeState OverlayRuntimeController::currentState() const {
    return m_state;
}

ny::domain::frame::FrameMetricsInfo OverlayRuntimeController::frameMetricsInfo() const {
    ny::domain::frame::FrameMetricsInfo info;
    if (!m_frameMetricsService->isRunning()) {
        info.status = "captura de FPS parada (sem jogo detectado)";
        return info;
    }
    const auto m = m_frameMetricsService->currentMetrics();
    // Com a captura ativa, vale o processo realmente medido (0 = nenhum elegível, mesmo
    // com um jogo detectado na lista de bloqueados); sem captura, o alvo configurado.
    info.processId     = static_cast<std::uint32_t>(m.hookActive || m.processId > 0
                                                        ? m.processId
                                                        : m_frameMetricsService->trackedPid());
    // "active" = medindo um processo; sessão ETW ligada mas sem jogo/app 3D → false.
    info.captureActive = m.hookActive && info.processId != 0;
    info.processName   = (m.processName.isEmpty() && m_state.gameDetected && info.processId != 0
                              ? m_state.detectedGameName : m.processName).toStdString();
    info.graphicsApi   = m.graphicsApi.toStdString();
    if (m.hookActive && info.processId != 0) {
        info.fps = m.fps;
        if (m.frameTimeMs > 0.0f)    info.frameTimeMs    = m.frameTimeMs;
        if (m.frameTimeP99Ms > 0.0f) info.frameTimeP99Ms = m.frameTimeP99Ms;
    }
    info.presentMode = m.presentMode.toStdString();
    info.source      = m.source.toStdString();
    info.status      = m.statusText.toStdString();
    return info;
}

void OverlayRuntimeController::updateFromSettings() {
    // As configurações do overlay só afetam a EXIBIÇÃO; a captura continua sempre.
    recomputeState();
}

void OverlayRuntimeController::updateCaptureTarget(const QString& reason) {
    const auto detection = m_gameDetectionService->currentState();
    const bool game = detection.gameRunning && detection.processId > 0;

    if (m_backgroundCapture) {
        // Windows: sessão contínua; só troca o alvo (jogo ou automático).
        // Só detecção forte (jogo instalado / tela cheia) vira alvo fixo. A fraca (janela
        // ativa + memória alta) pegava qualquer app grande em foco; esses ficam com a regra
        // automática do backend (permitidos, tela cheia, primeiro plano + GPU 3D).
        const bool strongGame = game && (detection.installedGameMatch || detection.fullscreenAppDetected);
        const qint64 target = strongGame ? detection.processId : 0;
        if (!m_frameMetricsService->isRunning()) {
            m_frameMetricsService->start(target);
        } else if (m_frameMetricsService->trackedPid() != target) {
            qInfo().noquote() << "[Overlay] alvo de FPS:" << (target ? QString::number(target) : QStringLiteral("automático"))
                              << "(" << reason << ")";
            m_frameMetricsService->setTargetProcess(target);
        }
        return;
    }

    // Linux (hook / XCB Present): mede apenas o jogo detectado.
    if (game) {
        if (!m_frameMetricsService->isRunning()) {
            m_frameMetricsService->start(detection.processId);
        } else if (m_frameMetricsService->trackedPid() != detection.processId) {
            m_frameMetricsService->addPid(detection.processId);
        }
    } else if (m_frameMetricsService->isRunning()) {
        m_frameMetricsService->stop();
    }
}

void OverlayRuntimeController::recomputeState() {
    const auto detectionState = m_gameDetectionService->currentState();

    // ── Captura (independente do overlay) ─────────────────────────────────────
    updateCaptureTarget(detectionState.gameRunning ? QStringLiteral("jogo detectado")
                                                   : QStringLiteral("sem jogo"));

    // ── Histerese da detecção para a visibilidade do overlay ──────────────────
    if (detectionState.gameRunning) {
        m_gameHeld = true;
        m_gameLostTimer.stop();
    } else if (m_gameHeld && !m_gameLostTimer.isActive()) {
        m_gameLostTimer.start();
    }
    const bool gameForOverlay = detectionState.gameRunning || m_gameHeld;

    // ── Montar próximo estado ─────────────────────────────────────────────────
    RuntimeState nextState;
    nextState.configuredEnabled      = m_settings->overlayEnabled();
    nextState.autoEnableOnGameLaunch = m_settings->autoEnableOnGameLaunch();
    nextState.gameDetected           = detectionState.gameRunning;
    nextState.detectedGameName       = detectionState.gameRunning ? detectionState.gameName
                                                                  : m_state.detectedGameName;
    if (!gameForOverlay) {
        nextState.detectedGameName.clear();
    }
    nextState.overlayActive          = nextState.configuredEnabled
        && (!nextState.autoEnableOnGameLaunch || gameForOverlay);

    // ── Métricas de frame ─────────────────────────────────────────────────────
    const auto frameMetrics    = m_frameMetricsService->currentMetrics();
    nextState.fps              = frameMetrics.fps;
    nextState.frameTimeMs      = frameMetrics.frameTimeMs;
    nextState.frameTimeP99Ms   = frameMetrics.frameTimeP99Ms;
    nextState.graphicsApi      = frameMetrics.graphicsApi;
    nextState.fpsHookActive    = frameMetrics.hookActive;
    nextState.fpsHookPath      = hookLibPath();
    nextState.fpsStatusText    = frameMetrics.statusText;
    nextState.frameProcessName = frameMetrics.processName;

    // ── Resumo da captura (janela principal) ──────────────────────────────────
    QString captureText;
    if (!nextState.fpsStatusText.isEmpty()) {
        captureText = QStringLiteral("FPS indisponível (sem permissão ETW: admin ou grupo "
                                     "\"Usuários de log de desempenho\")");
    } else if (nextState.fps > 0.1f) {
        captureText = QStringLiteral("%1%2 • %3 FPS • %4 ms")
            .arg(nextState.frameProcessName.isEmpty() ? QString() : nextState.frameProcessName + QStringLiteral(" • "),
                 nextState.graphicsApi.isEmpty() ? QStringLiteral("API ?") : nextState.graphicsApi)
            .arg(qRound(nextState.fps))
            .arg(QString::number(nextState.frameTimeMs, 'f', 1));
    }

    // ── Textos de status ──────────────────────────────────────────────────────
    const QString gameText = QStringLiteral("%1 • %2")
        .arg(nextState.detectedGameName,
             detectionState.detectionReason.isEmpty()
                 ? QStringLiteral("detecção automática")
                 : detectionState.detectionReason);

    if (!nextState.configuredEnabled) {
        nextState.summaryText = QStringLiteral("Overlay desligado");
        nextState.detailText  = QStringLiteral("Captura em segundo plano ativa; ative o overlay no menu OVER para exibir em jogo.");
    } else if (nextState.autoEnableOnGameLaunch) {
        if (gameForOverlay) {
            nextState.summaryText = QStringLiteral("Overlay ativo automaticamente");
            nextState.detailText  = gameText;
        } else {
            nextState.summaryText = QStringLiteral("Aguardando jogo");
            nextState.detailText  = QStringLiteral("Monitorando %1 jogos indexados, apps em tela cheia e atividade alta de GPU.")
                .arg(QString::number(detectionState.indexedInstalledGames));
        }
    } else {
        nextState.summaryText = QStringLiteral("Overlay pronto");
        nextState.detailText  = QStringLiteral("Ativação manual habilitada independentemente de jogo aberto.");
    }

    // Subtítulo do overlay: estável (processo medido + API), sem números por segundo.
    if (!nextState.frameProcessName.isEmpty()) {
        nextState.overlaySubtitle = nextState.frameProcessName;
    } else if (gameForOverlay && !nextState.detectedGameName.isEmpty()) {
        nextState.overlaySubtitle = nextState.detectedGameName;
    } else {
        nextState.overlaySubtitle = QStringLiteral("Overlay pronto");
    }
    if (!nextState.graphicsApi.isEmpty()) {
        nextState.overlaySubtitle += QStringLiteral("  •  ") + nextState.graphicsApi;
    }

    if (!captureText.isEmpty()) {
        nextState.detailText += QStringLiteral(" • ") + captureText;
    }

    // Emite apenas se algo relevante mudou
    if (nextState.configuredEnabled      == m_state.configuredEnabled
     && nextState.autoEnableOnGameLaunch == m_state.autoEnableOnGameLaunch
     && nextState.gameDetected           == m_state.gameDetected
     && nextState.overlayActive          == m_state.overlayActive
     && nextState.detectedGameName       == m_state.detectedGameName
     && nextState.summaryText            == m_state.summaryText
     && nextState.detailText             == m_state.detailText
     && nextState.overlaySubtitle        == m_state.overlaySubtitle
     && qAbs(nextState.fps - m_state.fps) < 0.5f
     && qAbs(nextState.frameTimeMs - m_state.frameTimeMs) < 0.05f
     && nextState.graphicsApi            == m_state.graphicsApi
     && nextState.fpsHookActive          == m_state.fpsHookActive
     && nextState.fpsStatusText          == m_state.fpsStatusText
     && nextState.frameProcessName       == m_state.frameProcessName) {
        return;
    }

    m_state = nextState;
    emit stateChanged();
}

} // namespace ny::ui::services
