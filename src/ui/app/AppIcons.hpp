#pragma once
/**
 * @file AppIcons.hpp
 * @author Marcos Henrique
 * @date 29/11/2026
 * @brief Ícones FM+ do app (janela/barra de tarefas e bandeja), conforme o tema.
 *
 * Variantes (geradas por tools/icons/make_icons.py a partir da logo oficial):
 *   - 16/20/24 px: glifo FM+ sem tile (legível em tamanhos pequenos; lê bem em
 *     fundo claro e escuro).
 *   - 32+ px: tile arredondado ESCURO quando a barra de tarefas/bandeja está no modo
 *     escuro e tile CLARO quando está no modo claro.
 * No Windows o tema vem de SystemUsesLightTheme (barra de tarefas/bandeja), não do
 * tema dos apps. Em outras plataformas usa QStyleHints::colorScheme().
 * No macOS a barra de menus usa um ícone template monocromático (menuBarIcon).
 */
#ifndef NY_FUSION_MONITOR_APP_ICONS_HPP
#define NY_FUSION_MONITOR_APP_ICONS_HPP

#include <QIcon>
#include <QObject>
#include <QTimer>

namespace ny::ui::app {

enum class ShellTheme {
    Dark,
    Light,
};

class AppIcons final {
public:
    /// Tema da barra de tarefas/bandeja do sistema.
    [[nodiscard]] static ShellTheme systemShellTheme();
    /// Ícone multi-resolução do app para o tema dado (janela, barra de tarefas e bandeja).
    [[nodiscard]] static QIcon appIcon(ShellTheme theme);
    /// Ícone monocromático (máscara) para a barra de menus do macOS. Nas outras
    /// plataformas devolve appIcon(theme) colorido.
    [[nodiscard]] static QIcon menuBarIcon(ShellTheme theme);
};

/// Avisa quando o tema da barra de tarefas/bandeja muda.
class ShellThemeWatcher final : public QObject {
    Q_OBJECT

public:
    explicit ShellThemeWatcher(QObject* parent = nullptr);

    [[nodiscard]] ShellTheme current() const { return m_theme; }

signals:
    void themeChanged(ny::ui::app::ShellTheme theme);

private:
    void reevaluate();

    ShellTheme m_theme;
    QTimer     m_pollTimer;
};

} // namespace ny::ui::app

#endif // NY_FUSION_MONITOR_APP_ICONS_HPP
