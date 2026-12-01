// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
/**
 * @file MacAppIntegration.hpp
 * @brief Integração de ciclo de vida no macOS: clique no Dock, sleep/wake e
 *        mudança de rede. Sem política Accessory (o ícone no Dock fica visível
 *        para o reopen funcionar).
 */
#include <functional>
#include <QObject>

namespace ny::ui::app::mac {

class MacAppIntegration final : public QObject {
    Q_OBJECT

public:
    explicit MacAppIntegration(QObject* parent = nullptr);
    ~MacAppIntegration() override;

    /// Instala hooks (reopen no Dock, sleep/wake, path de rede). Só uma vez.
    void install();

signals:
    /// Clique no ícone do Dock (applicationShouldHandleReopen).
    void dockReopenRequested();
    /// App tornou-se ativo (não deve abrir a janela no arranque em --background).
    void applicationBecameActive();
    /// Sistema acordou (ou a sessão voltou). Reabrir SMC, mDNS, etc.
    void systemDidWake();
    /// Path de rede mudou (interface, Wi-Fi, etc.).
    void networkPathChanged();

private:
    void* m_observers{nullptr}; // NSMutableArray* de tokens
    void* m_pathMonitor{nullptr}; // nw_path_monitor_t
};

} // namespace ny::ui::app::mac
