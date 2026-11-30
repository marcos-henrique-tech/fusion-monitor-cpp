/**
 * @file AppShell.cpp
 * @author Marcos Henrique
 * @date 29/11/2026
 */
#include "AppShell.hpp"

#include <QApplication>
#include <QAction>
#include <QDebug>
#include <QFile>
#include <QFont>
#include <QIcon>
#include <QMenu>
#include <QPainter>
#include <QPixmap>
#include <QSystemTrayIcon>

#include "MonitorRuntime.hpp"
#include "qt/MainWindow.hpp"
#include "services/OverlayRuntimeController.hpp"

namespace ny::ui::app {

namespace {

/// Ícone gerado em runtime (o projeto ainda não tem arte de ícone).
QIcon makeAppIcon() {
    QIcon icon;
    for (const int size : {16, 20, 24, 32, 48, 64}) {
        QPixmap pixmap(size, size);
        pixmap.fill(Qt::transparent);
        QPainter painter(&pixmap);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(0x0B, 0x1A, 0x2A));
        const qreal radius = size * 0.22;
        painter.drawRoundedRect(QRectF(0, 0, size, size), radius, radius);
        painter.setPen(QColor(0x00, 0xCC, 0xFF));
        QFont font = painter.font();
        font.setBold(true);
        font.setPixelSize(qMax(7, static_cast<int>(size * 0.5)));
        painter.setFont(font);
        painter.drawText(QRectF(0, 0, size, size), Qt::AlignCenter, QStringLiteral("NF"));
        painter.end();
        icon.addPixmap(pixmap);
    }
    return icon;
}

} // namespace

AppShell::AppShell(const LaunchOptions& options, QObject* parent)
    : QObject(parent)
    , m_options(options)
{
    QApplication::setQuitOnLastWindowClosed(false);   // quem decide sair é o AppShell
    QApplication::setWindowIcon(makeAppIcon());
    applyTheme();

    m_runtime = std::make_unique<MonitorRuntime>();
    connect(m_runtime.get(), &MonitorRuntime::frameMetricsUpdated, this, &AppShell::updateTrayToolTip);
    connect(m_runtime.get(), &MonitorRuntime::captureStateChanged, this, &AppShell::updateTrayToolTip);

    if (!m_options.headless && QSystemTrayIcon::isSystemTrayAvailable()) {
        setupTray();
    }

    const bool startHidden = m_options.background || m_options.headless;
    if (!startHidden) {
        showMainWindow();
    } else if (m_tray) {
        qInfo().noquote() << "[App] modo em segundo plano: captura ativa, janela disponível pela bandeja";
    } else {
        qInfo().noquote() << "[App] modo headless: captura ativa sem janela; encerre com --quit";
    }
}

AppShell::~AppShell() {
    // Visões primeiro; o runtime (e a sessão ETW) por último.
    m_window.reset();
    delete m_tray;
    m_tray = nullptr;
    m_trayMenu.reset();
    m_runtime.reset();
}

void AppShell::applyTheme() {
    QFile file(QStringLiteral(":/styles/theme.qss"));
    if (file.open(QFile::ReadOnly | QFile::Text)) {
        qApp->setStyleSheet(QString::fromUtf8(file.readAll()));
    }
}

void AppShell::setupTray() {
    m_trayMenu = std::make_unique<QMenu>();
    QAction* openAction = m_trayMenu->addAction(QStringLiteral("Abrir NyFusion Monitor"));
    connect(openAction, &QAction::triggered, this, &AppShell::showMainWindow);
    m_trayMenu->addSeparator();
    QAction* quitAction = m_trayMenu->addAction(QStringLiteral("Sair"));
    connect(quitAction, &QAction::triggered, this, &AppShell::quit);

    m_tray = new QSystemTrayIcon(QApplication::windowIcon(), this);
    m_tray->setContextMenu(m_trayMenu.get());
    connect(m_tray, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick) {
            showMainWindow();
        }
    });
    updateTrayToolTip();
    m_tray->show();
    qInfo().noquote() << "[App] ícone na bandeja ativo";
}

void AppShell::updateTrayToolTip() {
    if (!m_tray) {
        return;
    }
    const auto state = m_runtime->capture().currentState();
    QString text = QStringLiteral("NyFusion Monitor");
    if (state.fpsHookActive && !state.frameProcessName.isEmpty() && state.fps > 0.0f) {
        text += QStringLiteral("\n%1  •  %2 FPS")
                    .arg(state.frameProcessName, QString::number(state.fps, 'f', 0));
    } else if (!state.fpsStatusText.isEmpty()) {
        text += QStringLiteral("\n") + state.fpsStatusText;
    } else {
        text += QStringLiteral("\nCaptura em segundo plano ativa");
    }
    text = text.left(120);   // limite do tooltip da bandeja no Windows
    if (text != m_trayToolTip) {
        m_trayToolTip = text;
        m_tray->setToolTip(text);
    }
}

void AppShell::showMainWindow() {
    if (!m_window) {
        m_window = std::make_unique<ny::ui::qt::MainWindow>(*m_runtime);
        // Com bandeja: fechar/minimizar esconde. Headless (sem bandeja): fechar volta ao
        // modo headless. Sem bandeja no modo normal: fechar encerra, como antes.
        m_window->setHideOnMinimize(m_tray != nullptr);
        m_window->setHideOnClose(m_tray != nullptr || m_options.headless || m_options.background);
        connect(m_window.get(), &ny::ui::qt::MainWindow::quitRequested, this, &AppShell::quit);
        qInfo().noquote() << "[App] janela principal criada";
    }
    m_window->showNormal();
    m_window->raise();
    m_window->activateWindow();
}

void AppShell::handleCommand(const QString& command) {
    qInfo().noquote() << "[App] comando de outra instância:" << command;
    if (command == QLatin1String("show")) {
        showMainWindow();
    } else if (command == QLatin1String("quit")) {
        quit();
    }
    // "background": já estamos rodando; nada a fazer.
}

void AppShell::quit() {
    qInfo().noquote() << "[App] encerrando (parando captura e sessão ETW)";
    QCoreApplication::quit();
}

} // namespace ny::ui::app