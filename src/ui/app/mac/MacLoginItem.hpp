// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
/**
 * @file MacLoginItem.hpp
 * @brief Iniciar no login: SMAppService no macOS 13+, LaunchAgent no 12.
 */
#include <QString>

namespace ny::ui::app::mac {

enum class LoginItemStatus {
    Disabled,
    Enabled,
    RequiresApproval, ///< macOS 13+: o utilizador precisa confirmar em Ajustes
    Error,
};

class MacLoginItem final {
public:
    [[nodiscard]] static LoginItemStatus status();
    [[nodiscard]] static bool isEnabled();
    /// Liga ou desliga o item de login. Em caso de falha, preenche errorOut.
    static bool setEnabled(bool enabled, QString* errorOut = nullptr);
    [[nodiscard]] static QString statusText();
};

} // namespace ny::ui::app::mac
