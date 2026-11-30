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

class QMenu;
class QSystemTrayIcon;

namespace ny::ui::qt {
class MainWindow;
}

namespace ny::ui::app {

class MonitorRuntime;
class ShellThemeWatcher;

struct LaunchOptions final {
    bool background{false};   ///< inicia sem janela, só na bandeja
    bool headless{false};     ///< inicia sem janela e sem bandeja
};

class AppShell final : public QObject {
    Q_OBJECT

public:
    explicit AppShell(const LaunchOptions& options, QObject* parent = nullptr);
    ~AppShell() override;

    AppShell(const AppShell&) = delete;
    AppShell& operator=(const AppShell&) = delete;

    /// Comandos vindos de outra execução: "show", "background" (nada a fazer) ou "quit".
    void handleCommand(const QString& command);

    void showMainWindow();
    /// Encerra o processo de verdade (a sessão ETW fecha nos destrutores).
    void quit();

private:
    void setupTray();
    void updateTrayToolTip();
    void applyIcons();                ///< troca a variante da logo quando o tema muda
    static void applyTheme();

    LaunchOptions m_options;
    std::unique_ptr<MonitorRuntime>       m_runtime;
    std::unique_ptr<QMenu>                m_trayMenu;
    QSystemTrayIcon*                      m_tray{nullptr};
    std::unique_ptr<ny::ui::qt::MainWindow> m_window;
    QString                               m_trayToolTip;
    ShellThemeWatcher*                    m_themeWatcher{nullptr};
};

} // namespace ny::ui::app

#endif // NY_FUSION_MONITOR_APP_SHELL_HPP