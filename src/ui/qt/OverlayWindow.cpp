/**
 * @file OverlayWindow.cpp
 * @author Marcos Henrique
 * @date 16/05/2026
 */
#include "OverlayWindow.hpp"

#include <algorithm>
#include <optional>

#include <QCursor>
#include <QFrame>
#include <QGridLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QLayoutItem>
#include <QRegularExpression>
#include <QScreen>
#include <QShowEvent>
#include <QTimer>
#include <QVBoxLayout>
#include <QWindow>

#include "viewmodels/OverlaySettingsViewModel.hpp"

#if defined(Q_OS_WIN)
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#endif

namespace ny::ui::qt {
namespace {
constexpr int kOverlayMargin = 18;
constexpr int kMaxHistoryPoints = 20;

void clearLayout(QLayout* layout) {
    if (!layout) {
        return;
    }

    while (QLayoutItem* item = layout->takeAt(0)) {
        if (item->layout()) {
            clearLayout(item->layout());
        }

        if (item->widget()) {
            item->widget()->deleteLater();
        }

        delete item;
    }
}

QString metricTitleForId(const QString& metricId) {
    for (const auto& definition : ny::ui::viewmodels::OverlaySettingsViewModel::availableMetrics()) {
        if (definition.id == metricId) {
            return definition.title;
        }
    }
    return metricId;
}
} // namespace

OverlayWindow::OverlayWindow(QWidget* parent)
    : QWidget(parent)   // parent deve ser sempre nullptr — janela totalmente independente
    , m_settings(std::make_unique<ny::ui::viewmodels::OverlaySettingsViewModel>())
{
    // ── Janela completamente independente: não fecha o app, não herda o grupo ──
    setAttribute(Qt::WA_QuitOnClose, false);

    setObjectName(QStringLiteral("floatingOverlayWindow"));
    setAttribute(Qt::WA_TranslucentBackground, true);
    setAttribute(Qt::WA_ShowWithoutActivating, true);
    setAttribute(Qt::WA_TransparentForMouseEvents, true);
    setFocusPolicy(Qt::NoFocus);

    // ── Flags base: janela autônoma, sem borda, sem sombra, sem foco ──────────
    Qt::WindowFlags flags =
        Qt::Window
        | Qt::CustomizeWindowHint
        | Qt::FramelessWindowHint
        | Qt::WindowStaysOnTopHint
        | Qt::NoDropShadowWindowHint
        | Qt::WindowDoesNotAcceptFocus;

    // ── Plataforma: X11/XCB usa BypassWindowManagerHint (override_redirect=1) ─
    // Em sessões Wayland, o main.cpp já garante QT_QPA_PLATFORM=xcb (XWayland),
    // por isso "xcb" aqui indica tanto X11 nativo quanto XWayland.
    const QString platform = QGuiApplication::platformName();
    const bool isX11 = platform.startsWith(QStringLiteral("xcb"))
                    || platform == QStringLiteral("x11");
#if defined(Q_OS_LINUX)
    if (isX11) {
        // override_redirect = 1: o WM/compositor não gerencia esta janela
        flags |= Qt::BypassWindowManagerHint;
        setAttribute(Qt::WA_X11DoNotAcceptFocus, true);
    }
#else
    Q_UNUSED(isX11);
#endif
#if defined(Q_OS_WIN)
    // Janela de ferramenta: sem botão na barra de tarefas / Alt+Tab.
    flags |= Qt::Tool;
#endif

    setWindowFlags(flags);
    setWindowFlag(Qt::WindowTransparentForInput, true);

    // ── Timer de re-raise: garante que a janela permaneça acima mesmo que o ──
    // ── compositor ou o jogo tente empurrá-la para baixo ─────────────────────
#if defined(Q_OS_WIN)
    m_raiseTimer.setInterval(2000);   // SetWindowPos(HWND_TOPMOST) sem repaint; não precisa ser agressivo
#else
    m_raiseTimer.setInterval(400);
#endif
    connect(&m_raiseTimer, &QTimer::timeout, this, [this]() {
        if (m_overlayVisible) {
            keepOnTop();
        }
    });

    buildUi();
    refreshContent();
    syncVisibility();
}

OverlayWindow::~OverlayWindow() = default;

void OverlayWindow::reloadSettings() {
    m_settings->load();
    refreshContent();
    syncVisibility();
}

void OverlayWindow::setRuntimeState(const ny::ui::services::OverlayRuntimeController::RuntimeState& state) {
    m_runtimeState = state;
    refreshContent();
    syncVisibility();
}

void OverlayWindow::updateMetrics(
    const ny::ui::viewmodels::DashboardViewModel::CpuViewData& cpu,
    const ny::ui::viewmodels::DashboardViewModel::MemoryViewData& mem,
    const QList<ny::ui::viewmodels::DashboardViewModel::GpuViewData>& gpus
) {
    m_cpuData = cpu;
    m_memoryData = mem;
    m_gpuData = gpus;
    updateHistory();
    refreshContent();   // atualiza textos no lugar; geometria só muda se o tamanho mudar
}

void OverlayWindow::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    m_isMapped = true;
#if defined(Q_OS_WIN)
    // Nunca rouba foco do jogo e não aparece no Alt+Tab.
    const HWND hwnd = reinterpret_cast<HWND>(winId());
    const LONG_PTR ex = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    const LONG_PTR wanted = ex | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW;
    if (wanted != ex) {
        SetWindowLongPtrW(hwnd, GWL_EXSTYLE, wanted);
    }
#endif
    QTimer::singleShot(0, this, [this]() {
        if (m_overlayVisible) {
            updateGeometryIfNeeded();
            keepOnTop();
        }
    });
}

void OverlayWindow::buildUi() {
    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(0, 0, 0, 0);

    auto* surface = new QFrame(this);
    surface->setObjectName(QStringLiteral("floatingOverlaySurface"));
    auto* surfaceLayout = new QVBoxLayout(surface);
    surfaceLayout->setContentsMargins(14, 12, 14, 12);
    surfaceLayout->setSpacing(10);

    auto* headerRow = new QWidget(surface);
    headerRow->setObjectName(QStringLiteral("floatingOverlayHeader"));
    auto* headerLayout = new QHBoxLayout(headerRow);
    headerLayout->setContentsMargins(0, 0, 0, 0);
    headerLayout->setSpacing(8);

    auto* titleColumn = new QWidget(headerRow);
    auto* titleLayout = new QVBoxLayout(titleColumn);
    titleLayout->setContentsMargins(0, 0, 0, 0);
    titleLayout->setSpacing(2);

    m_titleLabel = new QLabel(QStringLiteral("NyFusion Overlay"), titleColumn);
    m_titleLabel->setObjectName(QStringLiteral("floatingOverlayTitle"));

    m_subtitleLabel = new QLabel(QStringLiteral("Aguardando métricas"), titleColumn);
    m_subtitleLabel->setObjectName(QStringLiteral("floatingOverlaySubtitle"));

    titleLayout->addWidget(m_titleLabel);
    titleLayout->addWidget(m_subtitleLabel);

    m_modeBadge = new QLabel(headerRow);
    m_modeBadge->setObjectName(QStringLiteral("floatingOverlayModeBadge"));

    headerLayout->addWidget(titleColumn, 1);
    headerLayout->addWidget(m_modeBadge, 0, Qt::AlignTop);

    auto* metricsHost = new QWidget(surface);
    auto* metricsLayout = new QGridLayout(metricsHost);
    metricsLayout->setContentsMargins(0, 0, 0, 0);
    metricsLayout->setHorizontalSpacing(8);
    metricsLayout->setVerticalSpacing(8);
    m_metricsLayout = metricsLayout;

    surfaceLayout->addWidget(headerRow);
    surfaceLayout->addWidget(metricsHost);
    rootLayout->addWidget(surface);

    m_surface = surface;
}

void OverlayWindow::rebuildCardsIfNeeded() {
    // Assinatura de layout: só recria os cards quando a configuração muda
    // (métricas escolhidas, tipo de exibição, rótulos, opacidade). Atualizações
    // de valores NUNCA destroem widgets — isso era a causa principal do pisca-pisca.
    const QStringList selectedMetricIds = m_settings->selectedMetricIds();
    QString signature = QString::number(m_settings->backgroundOpacity())
        + (m_settings->showLabels() ? QStringLiteral("|L|") : QStringLiteral("|-|"));
    for (const QString& metricId : selectedMetricIds) {
        signature += metricId + QLatin1Char(':')
            + QString::number(static_cast<int>(m_settings->metricDisplayType(metricId))) + QLatin1Char(';');
    }
    if (signature == m_layoutSignature) {
        return;
    }
    m_layoutSignature = signature;

    setUpdatesEnabled(false);

    for (auto& card : m_cards) {
        delete card.card;           // apagar o widget também o remove do layout
    }
    m_cards.clear();
    delete m_emptyLabel;
    m_emptyLabel = nullptr;
    clearLayout(m_metricsLayout);   // itens remanescentes (se houver)

    const int alpha = qRound((m_settings->backgroundOpacity() / 100.0) * 255.0);
    m_surface->setStyleSheet(QString(
        "QFrame#floatingOverlaySurface {"
        "background-color: rgba(7, 14, 24, %1);"
        "border: 1px solid rgba(22, 42, 60, 235);"
        "border-radius: 14px;"
        "}"
    ).arg(alpha));

    int metricIndex = 0;
    for (const QString& metricId : selectedMetricIds) {
        const auto displayType = m_settings->metricDisplayType(metricId);
        MetricCardWidgets w;
        w.id = metricId;
        w.card = new QFrame(m_surface);
        w.card->setObjectName(QStringLiteral("floatingOverlayMetricCard"));

        auto* cardLayout = new QVBoxLayout(w.card);
        cardLayout->setContentsMargins(10, 9, 10, 9);
        cardLayout->setSpacing(3);

        w.title = new QLabel(metricTitleForId(metricId), w.card);
        w.title->setObjectName(QStringLiteral("floatingOverlayMetricTitle"));
        w.title->setVisible(m_settings->showLabels());
        cardLayout->addWidget(w.title);

        if (displayType != ny::ui::viewmodels::OverlaySettingsViewModel::MetricDisplayType::ChartOnly) {
            w.value = new QLabel(w.card);
            w.value->setObjectName(QStringLiteral("floatingOverlayMetricValue"));
            w.value->setStyleSheet(QStringLiteral("color: %1;").arg(metricAccentColor(metricId)));
            QFont valueFont = w.value->font();
            valueFont.setBold(true);
            valueFont.setPointSize(displayType == ny::ui::viewmodels::OverlaySettingsViewModel::MetricDisplayType::NumberOnly
                                       ? 15 : 14);
            w.value->setFont(valueFont);
            // Largura mínima estável: "99 FPS" → "100 FPS" não pode mudar o tamanho da janela.
            const QFontMetrics fm(valueFont);
            w.value->setMinimumWidth(fm.horizontalAdvance(QStringLiteral("Direct3D 12 ")));
            cardLayout->addWidget(w.value);
        }

        if (displayType != ny::ui::viewmodels::OverlaySettingsViewModel::MetricDisplayType::NumberOnly) {
            w.trend = new QLabel(w.card);
            w.trend->setObjectName(QStringLiteral("floatingOverlayMetricTrend"));
            cardLayout->addWidget(w.trend);
        }

        m_metricsLayout->addWidget(w.card, metricIndex / 2, metricIndex % 2);
        m_cards.push_back(w);
        ++metricIndex;
    }

    if (metricIndex == 0) {
        m_emptyLabel = new QLabel(QStringLiteral("Selecione métricas no menu OVER."), m_surface);
        m_emptyLabel->setObjectName(QStringLiteral("floatingOverlaySubtitle"));
        m_metricsLayout->addWidget(m_emptyLabel, 0, 0);
    }

    setUpdatesEnabled(true);
}

void OverlayWindow::refreshContent() {
    if (!m_metricsLayout || !m_surface || !m_titleLabel || !m_subtitleLabel || !m_modeBadge) {
        return;
    }

    rebuildCardsIfNeeded();

    setTextIfChanged(m_titleLabel,
        m_runtimeState.overlayActive && !m_runtimeState.detectedGameName.isEmpty()
            ? QStringLiteral("NyFusion • %1").arg(m_runtimeState.detectedGameName)
            : QStringLiteral("NyFusion Overlay"));

    // Subtítulo estável (sem números por segundo) e cortado na largura atual,
    // para não redimensionar a janela.
    {
        const QString subtitle = m_runtimeState.overlaySubtitle.isEmpty()
            ? QStringLiteral("Overlay pronto")
            : m_runtimeState.overlaySubtitle;
        const int available = m_subtitleLabel->width() > 60 ? m_subtitleLabel->width() : 260;
        setTextIfChanged(m_subtitleLabel,
            m_subtitleLabel->fontMetrics().elidedText(subtitle, Qt::ElideRight, available));
        if (m_subtitleLabel->toolTip() != subtitle) {
            m_subtitleLabel->setToolTip(subtitle);
        }
    }

    // Badge: FPS ao vivo / sem captura / ao vivo. O stylesheet só é trocado
    // quando o estado do badge muda (re-polish custa um repaint completo).
    QString badgeText;
    QString badgeKey;
    if (m_runtimeState.fps > 0.1f) {
        badgeText = QStringLiteral("%1 FPS").arg(qRound(m_runtimeState.fps));
        badgeKey = QStringLiteral("fps");
    } else if (m_runtimeState.gameDetected && !m_runtimeState.fpsHookActive) {
        badgeText = m_runtimeState.fpsStatusText.isEmpty() ? QStringLiteral("HOOK OFF") : QStringLiteral("SEM FPS");
        badgeKey = QStringLiteral("off");
    } else {
        badgeText = QStringLiteral("AO VIVO");
        badgeKey = QStringLiteral("live");
    }
    setTextIfChanged(m_modeBadge, badgeText);
    if (badgeKey != m_badgeKey) {
        m_badgeKey = badgeKey;
        if (badgeKey == QStringLiteral("fps")) {
            m_modeBadge->setStyleSheet(QStringLiteral("color: #39D353;"));
        } else if (badgeKey == QStringLiteral("off")) {
            m_modeBadge->setStyleSheet(QStringLiteral("color: #F0A830; font-weight: bold;"));
        } else {
            m_modeBadge->setStyleSheet(QString());
        }
    }
    if (m_modeBadge->toolTip() != m_runtimeState.fpsStatusText) {
        m_modeBadge->setToolTip(m_runtimeState.fpsStatusText);
    }

    // Valores: atualização no lugar (setText só quando muda).
    for (const auto& w : m_cards) {
        if (w.value) {
            setTextIfChanged(w.value, formattedMetricValue(currentMetricValue(w.id)));
        }
        if (w.trend) {
            setTextIfChanged(w.trend, trendString(w.id));
        }
    }

    // Banner do hook LD_PRELOAD (só Linux): criado uma vez, depois apenas mostrado/ocultado.
    const bool needsHookBanner = m_runtimeState.gameDetected
                              && !m_runtimeState.fpsHookActive
                              && !m_runtimeState.fpsHookPath.isEmpty();
    if (needsHookBanner && !m_hookBanner) {
        if (auto* surfaceLayout = qobject_cast<QVBoxLayout*>(m_surface->layout())) {
            m_hookBanner = new QLabel(m_surface);
            m_hookBanner->setObjectName(QStringLiteral("hookHintBanner"));
            m_hookBanner->setWordWrap(true);
            m_hookBanner->setStyleSheet(
                QStringLiteral("color: #F0A830; font-size: 9px; padding: 4px 2px 2px 2px;"));
            surfaceLayout->addWidget(m_hookBanner);
        }
    }
    if (m_hookBanner) {
        if (needsHookBanner) {
            setTextIfChanged(m_hookBanner, QStringLiteral(
                "⚠ FPS indisponível — adicione nas opções do Steam:\n"
                "LD_PRELOAD=%1 %%command%%").arg(m_runtimeState.fpsHookPath));
        }
        if (m_hookBanner->isVisible() != needsHookBanner) {
            m_hookBanner->setVisible(needsHookBanner);
        }
    }

    updateGeometryIfNeeded();
}

void OverlayWindow::setTextIfChanged(QLabel* label, const QString& text) {
    if (label && label->text() != text) {
        label->setText(text);
    }
}

void OverlayWindow::updateGeometryIfNeeded() {
    if (!m_overlayVisible) {
        return;   // fora da tela / inativo: nada a reposicionar
    }
    const QSize hint = sizeHint().expandedTo(minimumSizeHint());
    if (hint.isValid() && hint != size()) {
        resize(hint);
    }
    moveToConfiguredPosition();
}

void OverlayWindow::syncVisibility() {
    const bool shouldRemainMapped = m_runtimeState.configuredEnabled;
    const bool shouldBeVisible =
        m_runtimeState.overlayActive && !m_settings->selectedMetricIds().isEmpty();

    if (shouldRemainMapped && !m_isMapped) {
        // Mapeia uma única vez (fora da tela) e mantém o HWND vivo; depois só move.
        if (m_surface) {
            m_surface->setVisible(false);
        }
        move(-10000, -10000);
        show();
        m_isMapped = true;
        m_overlayVisible = false;
    }

    if (!shouldRemainMapped) {
        m_raiseTimer.stop();
        if (isVisible() || m_isMapped) {
            hide();
        }
        m_isMapped = false;
        m_overlayVisible = false;
        return;
    }

    applyPassiveVisibility(shouldBeVisible);
}

void OverlayWindow::applyPassiveVisibility(const bool active) {
    if (active == m_overlayVisible && (active ? isVisible() : true)) {
        // Sem transição: nada de show/move/raise a cada atualização.
        return;
    }

    if (active) {
        if (!isVisible()) {
            show();
            m_isMapped = true;
        }
        if (m_surface && !m_surface->isVisible()) {
            m_surface->setVisible(true);
        }
        m_overlayVisible = true;
        updateGeometryIfNeeded();
        keepOnTop();
        if (!m_raiseTimer.isActive()) {
            m_raiseTimer.start();
        }
        return;
    }

    // Overlay inativo: para o timer e empurra para fora da tela (sem destruir o HWND
    // nem redimensionar — o tamanho volta igual na próxima ativação).
    m_raiseTimer.stop();
    m_overlayVisible = false;
    if (m_surface) {
        m_surface->setVisible(false);
    }
    move(-10000, -10000);
}

void OverlayWindow::keepOnTop() {
    if (!isVisible()) {
        return;
    }
#if defined(Q_OS_WIN)
    // Reafirma TOPMOST sem ativar, mover, redimensionar nem repintar.
    // (QWidget::raise() usa HWND_TOP e gera WM_WINDOWPOSCHANGED → Qt re-sincroniza geometria.)
    const HWND hwnd = reinterpret_cast<HWND>(winId());
    SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER
                 | SWP_NOSENDCHANGING | SWP_NOREDRAW);
#else
    raise();
    if (windowHandle()) {
        windowHandle()->raise();
    }
#endif
}
QScreen* OverlayWindow::targetScreen() const {
    if (windowHandle() && windowHandle()->screen()) {
        return windowHandle()->screen();
    }

    if (QScreen* cursorScreen = QGuiApplication::screenAt(QCursor::pos())) {
        return cursorScreen;
    }

    return QGuiApplication::primaryScreen();
}

void OverlayWindow::moveToConfiguredPosition() {
    QScreen* screen = targetScreen();
    if (!screen) {
        return;
    }

    // Usa a geometria física total da tela: o jogo em fullscreen ocupa screen->geometry(),
    // não screen->availableGeometry() (que exclui taskbar/painéis do OS).
    const QRect available = screen->geometry();
    const int overlayWidth = width();
    const int overlayHeight = height();

    QPoint position = available.topLeft() + QPoint(kOverlayMargin, kOverlayMargin);
    switch (m_settings->overlayPosition()) {
    case ny::ui::viewmodels::OverlaySettingsViewModel::OverlayPosition::TopLeft:
        position = QPoint(
            available.x() + kOverlayMargin,
            available.y() + kOverlayMargin
        );
        break;
    case ny::ui::viewmodels::OverlaySettingsViewModel::OverlayPosition::TopRight:
        position = QPoint(
            available.x() + available.width() - overlayWidth - kOverlayMargin,
            available.y() + kOverlayMargin
        );
        break;
    case ny::ui::viewmodels::OverlaySettingsViewModel::OverlayPosition::BottomLeft:
        position = QPoint(
            available.x() + kOverlayMargin,
            available.y() + available.height() - overlayHeight - kOverlayMargin
        );
        break;
    case ny::ui::viewmodels::OverlaySettingsViewModel::OverlayPosition::BottomRight:
        position = QPoint(
            available.x() + available.width() - overlayWidth - kOverlayMargin,
            available.y() + available.height() - overlayHeight - kOverlayMargin
        );
        break;
    }

    if (pos() != position) {
        move(position);
    }
}

void OverlayWindow::updateHistory() {
    const auto metricDefinitions = ny::ui::viewmodels::OverlaySettingsViewModel::availableMetrics();
    for (const auto& definition : metricDefinitions) {
        const std::optional<float> numericValue = parseNumericValue(currentMetricValue(definition.id));
        if (!numericValue.has_value()) {
            continue;
        }

        QVector<float>& history = m_metricHistory[definition.id];
        history.push_back(numericValue.value());
        while (history.size() > kMaxHistoryPoints) {
            history.removeFirst();
        }
    }
}

QString OverlayWindow::currentMetricValue(const QString& metricId) const {
    const auto gpu = !m_gpuData.isEmpty()
        ? m_gpuData.first()
        : ny::ui::viewmodels::DashboardViewModel::GpuViewData{};

    if (metricId == QStringLiteral("cpu_usage"))    return m_cpuData.usage;
    if (metricId == QStringLiteral("cpu_temp"))     return m_cpuData.temperature;
    if (metricId == QStringLiteral("cpu_clock"))    return m_cpuData.frequency;
    if (metricId == QStringLiteral("gpu_usage"))    return gpu.usage;
    if (metricId == QStringLiteral("gpu_temp"))     return gpu.temperature;
    if (metricId == QStringLiteral("gpu_clock"))    return gpu.frequency;
    if (metricId == QStringLiteral("ram_usage"))    return m_memoryData.usage;
    if (metricId == QStringLiteral("ram_available"))return m_memoryData.available;

    // ── Métricas de frame ─────────────────────────────────────────────────────
    if (metricId == QStringLiteral("fps")) {
        if (m_runtimeState.fps > 0.1f)
            return QStringLiteral("%1 FPS").arg(qRound(m_runtimeState.fps));
        if (m_runtimeState.gameDetected && !m_runtimeState.fpsHookActive)
            return m_runtimeState.fpsStatusText.isEmpty() ? QStringLiteral("Hook OFF") : QStringLiteral("Indisponível");
        return QStringLiteral("—");
    }
    if (metricId == QStringLiteral("frame_time")) {
        if (m_runtimeState.frameTimeMs > 0.1f)
            return QStringLiteral("%1 ms").arg(QString::number(m_runtimeState.frameTimeMs, 'f', 1));
        if (m_runtimeState.gameDetected && !m_runtimeState.fpsHookActive)
            return m_runtimeState.fpsStatusText.isEmpty() ? QStringLiteral("Hook OFF") : QStringLiteral("Indisponível");
        return QStringLiteral("—");
    }
    if (metricId == QStringLiteral("graphics_api")) {
        return m_runtimeState.graphicsApi.isEmpty()
            ? QStringLiteral("Aguardando…")
            : m_runtimeState.graphicsApi;
    }

    return QStringLiteral("Indisponível");
}

QString OverlayWindow::formattedMetricValue(const QString& rawValue) const {
    if (rawValue.isEmpty()) {
        return QStringLiteral("—");
    }


    return rawValue;
}

QString OverlayWindow::trendString(const QString& metricId) const {
    static const QString glyphs = QStringLiteral("▁▂▃▄▅▆▇█");

    const QVector<float> history = m_metricHistory.value(metricId);
    if (history.isEmpty()) {
        return QString(kMaxHistoryPoints, glyphs.at(0));   // largura fixa desde o início
    }

    const auto [minIt, maxIt] = std::minmax_element(history.cbegin(), history.cend());
    const float minValue = *minIt;
    const float maxValue = *maxIt;
    const float span = std::max(0.001f, maxValue - minValue);

    QString trend;
    trend.reserve(kMaxHistoryPoints);
    // Preenche à esquerda: a linha de tendência tem sempre a mesma largura.
    for (int i = static_cast<int>(history.size()); i < kMaxHistoryPoints; ++i) {
        trend.append(glyphs.at(0));
    }
    for (const float value : history) {
        const float normalized = (value - minValue) / span;
        const int glyphIndex = qBound(0, qRound(normalized * (glyphs.size() - 1)), glyphs.size() - 1);
        trend.append(glyphs.at(glyphIndex));
    }
    return trend;
}


std::optional<float> OverlayWindow::parseNumericValue(const QString& rawValue) {
    static const QRegularExpression re(QStringLiteral(R"([-+]?\d+(?:[\.,]\d+)?)"));
    const auto match = re.match(rawValue);
    if (!match.hasMatch()) {
        return std::nullopt;
    }

    bool ok = false;
    const float value = match.captured(0).replace(',', '.').toFloat(&ok);
    if (!ok) {
        return std::nullopt;
    }
    return value;
}

QString OverlayWindow::metricAccentColor(const QString& metricId) {
    if (metricId.startsWith(QStringLiteral("cpu_")))      return QStringLiteral("#FF9A00"); // laranja
    if (metricId.startsWith(QStringLiteral("gpu_")))      return QStringLiteral("#00CCEE"); // ciano
    if (metricId == QStringLiteral("fps"))                return QStringLiteral("#39D353"); // verde
    if (metricId == QStringLiteral("frame_time"))         return QStringLiteral("#39D353"); // verde
    if (metricId == QStringLiteral("graphics_api"))       return QStringLiteral("#7FD6FF"); // azul claro
    return QStringLiteral("#B78CFF");                                                        // roxo (RAM etc.)
}

} // namespace ny::ui::qt



