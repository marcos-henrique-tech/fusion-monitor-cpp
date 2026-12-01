/**
 * @file MainWindow.cpp
 * @author Marcos Henrique
 * @date 04/01/2026
 */
#include "MainWindow.hpp"

#include <QApplication>
#include <QCloseEvent>
#include <QDialog>
#include <QEvent>
#include <QTimer>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QStyle>
#include <QToolButton>
#include <QVBoxLayout>

#include "app/MonitorRuntime.hpp"
#include "dashboard/DashboardPage.hpp"
#include "OverlaySettingsDialog.hpp"
#include "services/OverlayRuntimeController.hpp"
#include "viewmodels/DashboardViewModel.hpp"

namespace ny::ui::qt {

// ── Sidebar helper ────────────────────────────────────────────────────────────
static QToolButton* makeSideBtn(const QString& icon, const QString& label,
                                 QWidget* parent)
{
    auto* btn = new QToolButton(parent);
    btn->setObjectName("sideBtn");
    btn->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    btn->setCheckable(true);
    btn->setAutoExclusive(true);

    // Icon via font/text trick: use the Unicode char as a label in a QIcon-less
    // button; the "icon" param is displayed as the large char above the text.
    btn->setText(label);
    btn->setProperty("iconChar", icon);

    // Create a custom widget-based button: icon label + text label
    // (simpler: just use rich-text in a QLabel sub-layout)
    // We override display in the stylesheet using ::before pseudo → not in Qt QSS
    // Instead, build a compound label:
    btn->setText(icon + "\n" + label);
    btn->setToolButtonStyle(Qt::ToolButtonTextOnly);

    btn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    btn->setFixedHeight(56);
    return btn;
}

// ── buildSidebar ─────────────────────────────────────────────────────────────
void MainWindow::buildSidebar(QWidget* sideWidget) {
    auto* layout = new QVBoxLayout(sideWidget);
    layout->setContentsMargins(0, 8, 0, 8);
    layout->setSpacing(2);

    // Brand badge
    auto* badge = new QLabel("NF", sideWidget);
    badge->setObjectName("sidebarBadge");
    badge->setAlignment(Qt::AlignCenter);
    badge->setFixedHeight(44);
    layout->addWidget(badge);

    layout->addSpacing(6);

    // Única página de conteúdo: o dashboard (HOME). OVER e MOBILE abrem
    // diálogos. Itens sem página, ou que só repetiam controles do dashboard,
    // não entram no menu.
    struct NavItem { QString icon; QString text; };
    const NavItem items[] = {
        { "⌂",  "HOME"   },
        { "⚡",  "OVER"   },
        { "⇄",  "MOBILE" },
    };

    for (const auto& item : items) {
        auto* btn = makeSideBtn(item.icon, item.text, sideWidget);
        if (item.text == "HOME") {
            m_homeBtn = btn;
            m_activeSideBtn = btn;
            btn->setChecked(true);
            connect(btn, &QToolButton::clicked, this, [this, btn]() {
                m_activeSideBtn = btn;
            });
        } else if (item.text == "OVER") {
            m_overlayBtn = btn;
            btn->setCheckable(false);
            btn->setAutoExclusive(false);
            btn->setToolTip(QStringLiteral("Abrir configuração do overlay"));
            connect(btn, &QToolButton::clicked, this, &MainWindow::openOverlaySettingsDialog);
        } else if (item.text == "MOBILE") {
            btn->setCheckable(false);
            btn->setAutoExclusive(false);
            btn->setToolTip(QStringLiteral("Conectar celular/tablet (pareamento e status do servidor)"));
            connect(btn, &QToolButton::clicked, this, &MainWindow::mobileRequested);
        }
        layout->addWidget(btn);
    }

    layout->addStretch();
}

// ── buildTopbar ───────────────────────────────────────────────────────────────
void MainWindow::buildTopbar(QWidget* topWidget) {
    auto* layout = new QHBoxLayout(topWidget);
    layout->setContentsMargins(16, 0, 20, 0);
    layout->setSpacing(6);

    // Left: logo accent + title
    auto* logoAccent = new QLabel("◈", topWidget);
    logoAccent->setObjectName("topbarAccent");

    auto* titleLabel = new QLabel(topWidget);
    titleLabel->setObjectName("topbarTitle");
    titleLabel->setTextFormat(Qt::RichText);
    titleLabel->setText(
        R"(<span style="color:#00CCFF;font-weight:700;letter-spacing:1px;">NyFusion</span>)"
        R"( <span style="color:#C8D8E8;font-weight:400;letter-spacing:2px;">MONITOR</span>)"
    );

    layout->addWidget(logoAccent);
    layout->addWidget(titleLabel);
    layout->addStretch();

    m_overlayStatusBadge = new QLabel(topWidget);
    m_overlayStatusBadge->setObjectName("topbarOverlayBadge");

    m_overlayDetailLabel = new QLabel(topWidget);
    m_overlayDetailLabel->setObjectName("topbarOverlayDetail");
    m_overlayDetailLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);

    // Right: version
    auto* versionLabel = new QLabel(topWidget);
    const QString appVersion = QCoreApplication::applicationVersion();
    versionLabel->setText(appVersion.startsWith(QLatin1Char('v')) ? appVersion
                                                                 : (QStringLiteral("v") + appVersion));
    versionLabel->setObjectName("topbarVersion");

    layout->addWidget(m_overlayStatusBadge);
    layout->addSpacing(8);
    layout->addWidget(m_overlayDetailLabel);
    layout->addSpacing(12);
    layout->addWidget(versionLabel);
}

// ── Constructor ───────────────────────────────────────────────────────────────
MainWindow::MainWindow(ny::ui::app::MonitorRuntime& runtime, QWidget* parent)
    : QMainWindow(parent)
    , m_runtime(runtime)
{
    setWindowTitle("NyFusion Monitor");
    resize(1360, 820);
    setMinimumSize(900, 580);

    // ── Root central widget ───────────────────────────────────────────────
    auto* central = new QWidget(this);
    central->setObjectName("mainSurface");
    setCentralWidget(central);

    auto* rootLayout = new QVBoxLayout(central);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    // ── Topbar ────────────────────────────────────────────────────────────
    auto* topbar = new QFrame(central);
    topbar->setObjectName("topbar");
    topbar->setFixedHeight(44);
    topbar->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    buildTopbar(topbar);
    rootLayout->addWidget(topbar);

    // ── Body (sidebar + content) ──────────────────────────────────────────
    auto* body = new QWidget(central);
    auto* bodyLayout = new QHBoxLayout(body);
    bodyLayout->setContentsMargins(0, 0, 0, 0);
    bodyLayout->setSpacing(0);
    rootLayout->addWidget(body, 1);

    // Sidebar
    m_sidebar = new QFrame(body);
    m_sidebar->setObjectName("sidebar");
    m_sidebar->setFixedWidth(72);
    m_sidebar->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
    buildSidebar(m_sidebar);
    bodyLayout->addWidget(m_sidebar);

    // Thin border line between sidebar and content
    auto* divider = new QFrame(body);
    divider->setObjectName("sidebarDivider");
    divider->setFixedWidth(1);
    bodyLayout->addWidget(divider);

    // Content area
    auto* contentArea = new QWidget(body);
    contentArea->setObjectName("contentArea");
    auto* contentLayout = new QVBoxLayout(contentArea);
    contentLayout->setContentsMargins(0, 0, 0, 0);
    contentLayout->setSpacing(0);
    bodyLayout->addWidget(contentArea, 1);

    m_dashboardPage = new ny::ui::dashboard::DashboardPage(contentArea);
    contentLayout->addWidget(m_dashboardPage, 1);

    wireSignals();
    // A janela pode abrir com a captura já rodando há tempo: mostra o estado atual.
    refreshDashboard();
    refreshOverlayRuntimeStatus();
}

MainWindow::~MainWindow() = default;

void MainWindow::closeEvent(QCloseEvent* event) {
    // Sair, --quit e logoff/desligamento precisam aceitar o close. Se ignorar
    // aqui, o Windows pode prender o encerramento e o processo não termina.
    if (m_quitting || qApp->isSavingSession()) {
        event->accept();
        return;
    }
    if (m_hideOnClose) {
        // Fechar a janela não para a captura: o processo segue em segundo plano.
        // hide() também tira o app da barra de tarefas; o ícone fica na bandeja.
        event->ignore();
        hide();
        emit hiddenToTray();
        return;
    }
    event->accept();
    emit quitRequested();
}

void MainWindow::changeEvent(QEvent* event) {
    QMainWindow::changeEvent(event);
    if (event->type() == QEvent::WindowStateChange && m_hideOnMinimize && !m_quitting && isMinimized()) {
        // Esconde na bandeja depois que o Windows terminar a animação de minimizar.
        QTimer::singleShot(0, this, [this]() {
            if (m_quitting || !isMinimized()) {
                return;
            }
            hide();
            setWindowState(windowState() & ~Qt::WindowMinimized);
            emit hiddenToTray();
        });
    }
}

void MainWindow::openOverlaySettingsDialog() {
    OverlaySettingsDialog dialog(this);
    dialog.exec();

    m_runtime.reloadOverlaySettings();

    if (m_activeSideBtn) {
        m_activeSideBtn->setChecked(true);
    } else if (m_homeBtn) {
        m_homeBtn->setChecked(true);
        m_activeSideBtn = m_homeBtn;
    }
}

void MainWindow::refreshOverlayRuntimeStatus() {
    if (!m_overlayStatusBadge || !m_overlayDetailLabel) {
        return;
    }

    const auto runtimeState = m_runtime.capture().currentState();
    m_overlayStatusBadge->setText(runtimeState.summaryText.toUpper());
    m_overlayStatusBadge->setProperty("active", runtimeState.overlayActive);
    m_overlayStatusBadge->setProperty("waiting", runtimeState.configuredEnabled && !runtimeState.overlayActive);
    m_overlayDetailLabel->setText(runtimeState.detailText);

    m_overlayStatusBadge->style()->unpolish(m_overlayStatusBadge);
    m_overlayStatusBadge->style()->polish(m_overlayStatusBadge);
}

void MainWindow::refreshDashboard() {
    const auto& dashboard = m_runtime.dashboard();
    m_dashboardPage->updateDashboard(dashboard.cpuData(), dashboard.memoryData(), dashboard.gpusData());
}

// ── wireSignals ───────────────────────────────────────────────────────────────
// Conexões com contexto `this`: somem sozinhas se a janela for destruída.
void MainWindow::wireSignals() {
    // Atualiza mesmo escondida: o histórico dos gráficos fica contínuo (widgets ocultos não pintam).
    connect(&m_runtime, &ny::ui::app::MonitorRuntime::hardwareUpdated, this, &MainWindow::refreshDashboard);
    connect(&m_runtime, &ny::ui::app::MonitorRuntime::captureStateChanged,
            this, &MainWindow::refreshOverlayRuntimeStatus);
}

} // namespace ny::ui::qt
