/**
 * @file AppShell.cpp
 * @author Marcos Henrique
 * @date 29/11/2026
 */
#include "AppShell.hpp"
#include "SingleInstance.hpp"

#include <QApplication>
#include <QAction>
#include <QActionGroup>
#include <QDateTime>
#include <QDebug>
#include <QFile>
#include <QGuiApplication>
#include <QMenu>
#include <QMessageBox>
#include <QSessionManager>
#include <QSettings>
#include <QStyle>
#include <QSystemTrayIcon>
#include <QTimer>

#if defined(Q_OS_WIN)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include "AppIcons.hpp"
#include "ThemeAppearance.hpp"
#include "MonitorRuntime.hpp"
#include "qt/MainWindow.hpp"
#include "qt/MobilePairingDialog.hpp"
#include "remote/PairingManager.hpp"
#include "remote/PairingQr.hpp"
#include "services/OverlayRuntimeController.hpp"

#if defined(Q_OS_MACOS)
#include "mac/MacAppIntegration.hpp"
#include "mac/MacLoginItem.hpp"
#include "mac/sensors/cpu/MacCpuFrequencySensor.hpp"
#include "mac/smc/MacSmcClient.hpp"
#endif

namespace ny::ui::app {

namespace {

/// Se existe um console só deste processo (ex.: --console), ele fica na barra de
/// tarefas e, se fechado, mata o app. Ele some junto com a janela principal quando
/// o app vai para a bandeja e volta quando a janela é reaberta. Console de um
/// terminal (compartilhado com o shell) não é tocado.
void setOwnConsoleVisible(bool visible) {
#if defined(Q_OS_WIN)
    static bool hiddenByUs = false;
    const HWND console = GetConsoleWindow();
    DWORD processes[2]{};
    if (console == nullptr || GetConsoleProcessList(processes, 2) != 1) {
        return;
    }
    if (!visible && IsWindowVisible(console)) {
        ShowWindow(console, SW_HIDE);
        hiddenByUs = true;
    } else if (visible && hiddenByUs) {
        ShowWindow(console, SW_SHOWNOACTIVATE);
        hiddenByUs = false;
    }
#else
    Q_UNUSED(visible);
#endif
}

} // namespace

AppShell::AppShell(const LaunchOptions& options, QObject* parent)
    : QObject(parent)
    , m_options(options)
{
    QApplication::setQuitOnLastWindowClosed(false);   // quem decide sair é o AppShell
    registerBundledFonts();
    // Logo FM+ (janela/barra de tarefas/bandeja) conforme o tema da barra de tarefas.
    m_themeWatcher = new ShellThemeWatcher(this);
    QApplication::setWindowIcon(AppIcons::appIcon(m_themeWatcher->current()));
    connect(m_themeWatcher, &ShellThemeWatcher::themeChanged, this, &AppShell::applyIcons);
    applyAppearanceStyleSheet();

    m_runtime = std::make_unique<MonitorRuntime>();
    connect(m_runtime.get(), &MonitorRuntime::frameMetricsUpdated, this, &AppShell::updateTrayToolTip);
    connect(m_runtime.get(), &MonitorRuntime::captureStateChanged, this, &AppShell::updateTrayToolTip);

    // Servidor LAN do app mobile: sobe junto com o runtime (inclusive --background/--headless).
    m_mobile = std::make_unique<ny::ui::remote::MobileServer>(*m_runtime, m_options.mobile);
    m_mobile->startIfEnabled();

    if (!m_options.headless && QSystemTrayIcon::isSystemTrayAvailable()) {
        setupTray();
    }

    // Logoff/desligamento e o fim do event loop não podem cair no hide-on-close.
    connect(qApp, &QGuiApplication::commitDataRequest, this, [this](QSessionManager&) {
        quit();
    }, Qt::DirectConnection);
    connect(qApp, &QCoreApplication::aboutToQuit, this, [this]() {
        if (m_window) {
            m_window->setQuitting(true);
        }
    });

#if defined(Q_OS_MACOS)
    setupMacIntegration();
#endif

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
    setWindowLiveConsumer(false);
    // Visões primeiro; depois o servidor mobile (avisa os clientes); o runtime (e a
    // sessão ETW) por último.
    m_mobileDialog.reset();
    m_window.reset();
    delete m_tray;
    m_tray = nullptr;
    m_trayMenu.reset();
    m_mobile.reset();
    m_runtime.reset();
}

void AppShell::setWindowLiveConsumer(const bool live) {
#if defined(Q_OS_MACOS)
    if (live == m_windowLiveConsumer) {
        return;
    }
    m_windowLiveConsumer = live;
    if (live) {
        ny::infra::mac::sensor::MacCpuFrequencySensor::addLiveConsumer();
    } else {
        ny::infra::mac::sensor::MacCpuFrequencySensor::removeLiveConsumer();
    }
#else
    m_windowLiveConsumer = live;
#endif
}

void AppShell::setupTray() {
    m_trayMenu = std::make_unique<QMenu>();
    QAction* openAction = m_trayMenu->addAction(QStringLiteral("Abrir NyFusion Monitor"));
    connect(openAction, &QAction::triggered, this, &AppShell::showMainWindow);
    QAction* mobileAction = m_trayMenu->addAction(QStringLiteral("Conectar celular…"));
    connect(mobileAction, &QAction::triggered, this, &AppShell::showMobilePairing);

#if defined(Q_OS_MACOS)
    m_trayMenu->addSeparator();
    m_loginItemAction = m_trayMenu->addAction(QStringLiteral("Iniciar ao entrar no login"));
    m_loginItemAction->setCheckable(true);
    syncLoginItemAction();
    connect(m_loginItemAction, &QAction::triggered, this, [this](bool checked) {
        QString error;
        if (!mac::MacLoginItem::setEnabled(checked, &error)) {
            qWarning().noquote() << "[App] item de login:" << error;
            QMessageBox::warning(m_window.get(), QStringLiteral("Iniciar no login"),
                                 error.isEmpty() ? QStringLiteral("Não foi possível alterar o item de login.") : error);
        } else if (!error.isEmpty()) {
            QMessageBox::information(m_window.get(), QStringLiteral("Iniciar no login"), error);
        }
        syncLoginItemAction();
    });

    QMenu* appearMenu = m_trayMenu->addMenu(QStringLiteral("Aparência"));
    auto* group = new QActionGroup(appearMenu);
    group->setExclusive(true);
    const auto current = appearanceMode();
    struct Item { AppearanceMode mode; const char* label; };
    for (const Item item : {
             Item{AppearanceMode::System, "Sistema"},
             Item{AppearanceMode::Dark, "Escuro"},
             Item{AppearanceMode::Light, "Claro"},
         }) {
        QAction* action = appearMenu->addAction(QString::fromUtf8(item.label));
        action->setCheckable(true);
        action->setChecked(current == item.mode);
        group->addAction(action);
        connect(action, &QAction::triggered, this, [this, mode = item.mode]() {
            setAppearanceMode(mode);
            applyIcons();
        });
    }
#endif

    m_trayMenu->addSeparator();
    QAction* quitAction = m_trayMenu->addAction(QStringLiteral("Sair"));
    connect(quitAction, &QAction::triggered, this, &AppShell::quit);

    // Sem ícone o QSystemTrayIcon não aparece ("setVisible: No Icon set") e o X esconderia
    // a janela sem ter onde reabrir. Se a logo FM+ faltar nos recursos, usa um ícone padrão.
    QIcon trayIcon = AppIcons::menuBarIcon(m_themeWatcher->current());
    if (trayIcon.isNull()) {
        trayIcon = QApplication::windowIcon();
    }
    if (trayIcon.isNull()) {
        qWarning().noquote() << "[App] logo FM+ ausente nos recursos; usando ícone padrão na bandeja";
        trayIcon = QApplication::style()->standardIcon(QStyle::SP_ComputerIcon);
    }
    m_tray = new QSystemTrayIcon(trayIcon, this);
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
        // Com bandeja: fechar/minimizar esconde. Sem bandeja, o X encerra o app.
        m_window->setHideOnMinimize(m_tray != nullptr);
        m_window->setHideOnClose(m_tray != nullptr);
        connect(m_window.get(), &ny::ui::qt::MainWindow::quitRequested, this, &AppShell::quit);
        connect(m_window.get(), &ny::ui::qt::MainWindow::mobileRequested, this, &AppShell::showMobilePairing);
        connect(m_window.get(), &ny::ui::qt::MainWindow::hiddenToTray, this, &AppShell::showCloseToTrayHintOnce);
        connect(m_window.get(), &ny::ui::qt::MainWindow::hiddenToTray, this, [this]() {
            setOwnConsoleVisible(false);
            setWindowLiveConsumer(false);
        });
        m_window->setWindowIcon(QApplication::windowIcon());
        qInfo().noquote() << "[App] janela principal criada";
    }
    setOwnConsoleVisible(true);
    m_window->showNormal();
    m_window->raise();
    m_window->activateWindow();
    setWindowLiveConsumer(true);
}

void AppShell::applyIcons() {
    const QIcon icon = AppIcons::appIcon(m_themeWatcher->current());
    if (icon.isNull()) {
        return;   // recursos ausentes: mantém os ícones atuais (a bandeja não pode ficar sem ícone)
    }
    QApplication::setWindowIcon(icon);
    if (m_tray) {
        m_tray->setIcon(AppIcons::menuBarIcon(m_themeWatcher->current()));
    }
    if (m_window) {
        m_window->setWindowIcon(icon);
    }
    qInfo().noquote() << "[App] tema da barra de tarefas mudou; ícones atualizados";
}

void AppShell::showMobilePairing() {
    if (!m_mobileDialog) {
        m_mobileDialog = std::make_unique<ny::ui::qt::MobilePairingDialog>(*m_mobile);
        m_mobileDialog->setWindowIcon(QApplication::windowIcon());
    }
    m_mobileDialog->show();
    m_mobileDialog->raise();
    m_mobileDialog->activateWindow();
}

QString AppShell::handleCommand(const QString& command) {
    qInfo().noquote() << "[App] comando de outra instância:" << command;
    if (command == QLatin1String("status")) {
#if defined(Q_OS_WIN)
        return ny::ui::app::SingleInstance::isProcessElevated()
            ? QStringLiteral("elevated=1")
            : QStringLiteral("elevated=0");
#else
        return QStringLiteral("elevated=0");
#endif
    } else if (command == QLatin1String("show")) {
        showMainWindow();
    } else if (command == QLatin1String("quit")) {
        quit();
    } else if (command == QLatin1String("pair")) {
        // Pareamento pelo terminal (--pair), útil em --background/--headless.
        if (!m_mobile->isRunning()) {
            return QStringLiteral("Servidor mobile parado: %1").arg(m_mobile->statusText());
        }
        auto& pairing = m_mobile->pairing();
        if (!pairing.isWindowOpen()) {
            pairing.openWindow();
        }
        const qint64 secs = QDateTime::currentDateTimeUtc().secsTo(pairing.windowExpiresAt());
        const QString payload = m_mobile->pairingQrPayload();
        QString text;
        text += QStringLiteral("Pareamento aberto por %1 s (uso único).\n").arg(secs);
        text += QStringLiteral("PIN: %1\n").arg(pairing.pin());
        text += QStringLiteral("Endereços:\n  ") + m_mobile->urls().join(QStringLiteral("\n  ")) + QLatin1Char('\n');
        text += QStringLiteral("QR (escaneie no app):\n") + ny::ui::remote::qr::toAscii(payload);
        text += QStringLiteral("QR payload: ") + payload;
        return text;
    }
    // "background": já estamos rodando; nada a fazer.
    return {};
}

void AppShell::quit() {
    if (m_window) {
        m_window->setQuitting(true);
    }
    qInfo().noquote() << "[App] encerrando (parando captura e sessão ETW)";
    QCoreApplication::quit();
}

void AppShell::showCloseToTrayHintOnce() {
    if (!m_tray) {
        return;
    }
    QSettings settings(QStringLiteral("Nyfari"), QStringLiteral("NyFusionMonitor"));
    const QString key = QStringLiteral("ui/closeToTrayHintShown");
    if (settings.value(key, false).toBool()) {
        return;
    }
    settings.setValue(key, true);
    m_tray->showMessage(
        QStringLiteral("NyFusion Monitor"),
        QStringLiteral("O NyFusion Monitor continua rodando na bandeja. Clique no ícone para reabrir."),
        QSystemTrayIcon::Information,
        4000);
}

#if defined(Q_OS_MACOS)

void AppShell::setupMacIntegration() {
    if (m_options.headless) {
        return;
    }
    m_macRecoverTimer = new QTimer(this);
    m_macRecoverTimer->setSingleShot(true);
    m_macRecoverTimer->setInterval(800);
    connect(m_macRecoverTimer, &QTimer::timeout, this, &AppShell::onMacWakeOrNetwork);

    m_macIntegration = new mac::MacAppIntegration(this);
    connect(m_macIntegration, &mac::MacAppIntegration::dockReopenRequested, this, &AppShell::onMacDockReopen);
    connect(m_macIntegration, &mac::MacAppIntegration::applicationBecameActive, this, &AppShell::onMacReopen);
    connect(m_macIntegration, &mac::MacAppIntegration::systemDidWake, this, &AppShell::scheduleMacRecover);
    connect(m_macIntegration, &mac::MacAppIntegration::networkPathChanged, this, &AppShell::scheduleMacRecover);
    m_macIntegration->install();
}

void AppShell::onMacReopen() {
    if (m_options.headless) {
        return;
    }
    // DidBecomeActive no arranque --background não deve criar a janela.
    if (m_window && (m_window->isHidden() || m_window->isMinimized())) {
        showMainWindow();
    }
}

void AppShell::onMacDockReopen() {
    if (m_options.headless) {
        return;
    }
    qInfo().noquote() << "[App] reabertura pedida pelo Dock";
    showMainWindow();
}

void AppShell::scheduleMacRecover() {
    if (m_macRecoverTimer) {
        m_macRecoverTimer->start();
    }
}

void AppShell::onMacWakeOrNetwork() {
    ny::infra::mac::smc::MacSmcClient::reopenAll();
    if (m_mobile) {
        m_mobile->recoverAfterNetworkOrPowerChange();
    }
    qInfo().noquote() << "[App] sleep/wake ou rede: SMC reaberto e anúncio mobile refeito";
}

void AppShell::syncLoginItemAction() {
    if (!m_loginItemAction) {
        return;
    }
    const bool enabled = mac::MacLoginItem::isEnabled();
    const QSignalBlocker blocker(m_loginItemAction);
    m_loginItemAction->setChecked(enabled);
    m_loginItemAction->setToolTip(mac::MacLoginItem::statusText());
}

#endif

} // namespace ny::ui::app
