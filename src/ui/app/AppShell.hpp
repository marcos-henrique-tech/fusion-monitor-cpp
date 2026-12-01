#pragma once
/**
 * @file AppShell.hpp
 * @author Marcos Henrique
 * @date 29/11/2026
 * @brief Casca do processo: dona do MonitorRuntime, do ícone de bandeja e da janela
 *        principal (criada sob demanda).
 *
 * Modos (main.cpp):
 *   - normal:       janela + bandeja. Fechar/minimizar esconde na bandeja.
 *   - --background: só bandeja, captura já rodando; a janela abre pela bandeja.
 *   - --headless:   sem janela e sem bandeja (coletor puro). Encerrar com --quit.
 * Sem bandeja disponível (alguns desktops Linux), --background vira --headless e,
 * no modo normal, fechar a janela encerra o app como antes.
 */
#ifndef NY_FUSION_MONITOR_APP_SHELL_HPP
#define NY_FUSION_MONITOR_APP_SHELL_HPP

#include <memory>

#include <QObject>
#include <QString>

#include "remote/MobileServer.hpp"

class QAction;
class QMenu;
class QSystemTrayIcon;
class QTimer;

namespace ny::ui::qt {
class MainWindow;
class MobilePairingDialog;
}

namespace ny::ui::app {

class MonitorRuntime;
class ShellThemeWatcher;

#if defined(Q_OS_MACOS)
namespace mac {
class MacAppIntegration;
}
#endif

struct LaunchOptions final {
    bool background{false};   ///< inicia sem janela, só na bandeja
    bool headless{false};     ///< inicia sem janela e sem bandeja
    ny::ui::remote::MobileServerOptions mobile;   ///< servidor LAN do app mobile
};

class AppShell final : public QObject {
    Q_OBJECT

public:
    explicit AppShell(const LaunchOptions& options, QObject* parent = nullptr);
    ~AppShell() override;

    AppShell(const AppShell&) = delete;
    AppShell& operator=(const AppShell&) = delete;

    /// Comandos vindos de outra execução: "show", "background" (nada a fazer), "quit" ou
    /// "pair" (abre o pareamento mobile). Retorna o texto devolvido a quem enviou.
    QString handleCommand(const QString& command);

    void showMainWindow();
    /// Tela "Conectar celular" (pareamento/status do servidor LAN).
    void showMobilePairing();
    /// Encerra o processo de verdade (a sessão ETW fecha nos destrutores).
    void quit();

private:
    void setupTray();
    void updateTrayToolTip();
    void applyIcons();                ///< troca a variante da logo quando o tema muda
    void showCloseToTrayHintOnce();   ///< balão da primeira vez que a janela vai pra bandeja
    void setWindowLiveConsumer(bool live);

#if defined(Q_OS_MACOS)
    void setupMacIntegration();
    void onMacReopen();
    void onMacDockReopen();
    void scheduleMacRecover();
    void onMacWakeOrNetwork();
    void syncLoginItemAction();
#endif

    LaunchOptions m_options;
    std::unique_ptr<MonitorRuntime>       m_runtime;
    std::unique_ptr<ny::ui::remote::MobileServer> m_mobile;
    std::unique_ptr<ny::ui::qt::MobilePairingDialog> m_mobileDialog;
    std::unique_ptr<QMenu>                m_trayMenu;
    QSystemTrayIcon*                      m_tray{nullptr};
    std::unique_ptr<ny::ui::qt::MainWindow> m_window;
    QString                               m_trayToolTip;
    ShellThemeWatcher*                    m_themeWatcher{nullptr};
    bool                                  m_windowLiveConsumer{false};
#if defined(Q_OS_MACOS)
    mac::MacAppIntegration*               m_macIntegration{nullptr};
    QTimer*                               m_macRecoverTimer{nullptr};
    QAction*                              m_loginItemAction{nullptr};
#endif
};

} // namespace ny::ui::app

#endif // NY_FUSION_MONITOR_APP_SHELL_HPP
