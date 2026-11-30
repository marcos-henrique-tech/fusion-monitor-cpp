#pragma once
/**
 * @file MainWindow.hpp
 * @author Marcos Henrique
 * @date 04/01/2026
 * @brief Janela principal com sidebar, topbar e dashboard.
 *
 * É só uma visão: a coleta, a captura e o overlay vivem no ny::ui::app::MonitorRuntime,
 * que pertence ao processo. A janela pode ser criada depois (modo --background),
 * escondida na bandeja e reaberta sem interromper a captura.
 */
#ifndef NY_FUSION_MONITOR_MAINWINDOW_HPP
#define NY_FUSION_MONITOR_MAINWINDOW_HPP

#include <QMainWindow>

class QFrame;
class QLabel;
class QToolButton;

namespace ny::ui::dashboard {
class DashboardPage;
}

namespace ny::ui::app {
class MonitorRuntime;
}

namespace ny::ui::qt {

class MainWindow final : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(ny::ui::app::MonitorRuntime& runtime, QWidget* parent = nullptr);
    ~MainWindow() override;

    /// true = fechar só esconde (bandeja/headless); false = fechar pede para sair.
    void setHideOnClose(bool hide) { m_hideOnClose = hide; }
    /// true = minimizar esconde na bandeja.
    void setHideOnMinimize(bool hide) { m_hideOnMinimize = hide; }

signals:
    /// Fechar a janela sem bandeja: o usuário quer sair do app.
    void quitRequested();
    /// Botão "MOBILE": abrir a tela de conexão/pareamento do app mobile.
    void mobileRequested();

protected:
    void closeEvent(QCloseEvent* event) override;
    void changeEvent(QEvent* event) override;

private:
    void buildSidebar(QWidget* parent);
    void buildTopbar(QWidget* parent);
    void wireSignals();
    void refreshDashboard();
    void openOverlaySettingsDialog();
    void refreshOverlayRuntimeStatus();

    ny::ui::app::MonitorRuntime& m_runtime;
    bool m_hideOnClose{false};
    bool m_hideOnMinimize{false};

    // ── Sidebar ──────────────────────────────────────────────────────────
    QFrame*      m_sidebar      { nullptr };
    QToolButton* m_homeBtn      { nullptr };
    QToolButton* m_overlayBtn   { nullptr };
    QToolButton* m_activeSideBtn{ nullptr };
    QLabel*      m_overlayStatusBadge{ nullptr };
    QLabel*      m_overlayDetailLabel{ nullptr };

    // ── Content ──────────────────────────────────────────────────────────
    ny::ui::dashboard::DashboardPage* m_dashboardPage{ nullptr };
};

} // namespace ny::ui::qt

#endif // NY_FUSION_MONITOR_MAINWINDOW_HPP