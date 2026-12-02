// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
/**
 * @file MacProcessProbe.hpp
 * @brief Primeiro plano e lista de processos no macOS, sem osascript/ps e
 *        sem permissão de Acessibilidade (NSWorkspace + libproc).
 */
#include <QString>
#include <QVector>
#include <cstdint>
#include <optional>

namespace ny::ui::services::mac {

struct MacFrontmostApp final {
    qint64 processId{0};
    QString name;
    QString executablePath;
    QString bundleId;
    bool fullscreen{false};
};

struct MacProcessInfo final {
    qint64 processId{0};
    QString processName;
    QString executablePath;
    QString bundleId;
    qint64 rssKb{0};
};

[[nodiscard]] std::optional<MacFrontmostApp> frontmostApplication();
[[nodiscard]] QVector<MacProcessInfo> listProcesses(qint64 excludePid = 0);
/// Só apps com política Regular/Accessory (não daemons). Inclui bundle id.
[[nodiscard]] QVector<MacProcessInfo> listGuiApplications(qint64 excludePid = 0);

} // namespace ny::ui::services::mac
