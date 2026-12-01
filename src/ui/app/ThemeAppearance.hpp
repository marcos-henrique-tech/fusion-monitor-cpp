// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
/**
 * @file ThemeAppearance.hpp
 * @brief Preferência de aparência (Sistema/Escuro/Claro) no macOS.
 *        No Windows e no Linux o app permanece no tema escuro de produto.
 */
#include <QColor>
#include <QString>

namespace ny::ui::app {

enum class AppearanceMode {
    System,
    Dark,
    Light,
};

[[nodiscard]] AppearanceMode appearanceMode();
void setAppearanceMode(AppearanceMode mode);
[[nodiscard]] QString appearanceModeKey(AppearanceMode mode);
[[nodiscard]] AppearanceMode appearanceModeFromKey(const QString& key);

/// true só no macOS quando o modo efetivo é claro.
[[nodiscard]] bool isLightAppearance();

void registerBundledFonts();
/// Carrega o QSS correspondente à aparência efetiva.
void applyAppearanceStyleSheet();

struct ThemePaint {
    QColor surface;      ///< fundo de gráfico/gauge
    QColor track;        ///< arco/trilha
    QColor grid;
    QColor mutedText;
    QColor secondaryText;
    QColor hairline;
};

[[nodiscard]] ThemePaint themePaint();

} // namespace ny::ui::app
