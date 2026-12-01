// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
/**
 * @file MacAppClassification.hpp
 * @brief Classifica apps no macOS (bundle id + LSApplicationCategoryType) para
 *        não tratar IDE, utilitário ou Electron como "jogo".
 */
#include <string>

namespace ny::infra::mac::app {

struct AppIdentity final {
    std::string bundleId;
    std::string processName;
    std::string executablePath;
    std::string category; ///< LSApplicationCategoryType, se conhecido
};

/// Completa bundleId/category a partir do .app no disco. Resultado cacheado.
void resolveBundleMetadata(AppIdentity& id);

[[nodiscard]] bool isGameCategory(const std::string& category);
/// Categorias claramente não-jogo (developer-tools, utilities, etc.).
[[nodiscard]] bool isNonGameCategory(const std::string& category);
[[nodiscard]] bool isGameInstallPath(const std::string& path);
/// Denylist por bundle id (prefixo) ou nome de processo. Prefere bundle id.
[[nodiscard]] bool isDeniedNonGame(const AppIdentity& id);

enum class GameAdmission { Denied, AcceptedGame, AcceptedStrongHeuristic, Rejected };

/// Política de admissão no macOS. Chama resolveBundleMetadata.
[[nodiscard]] GameAdmission admitAsGame(
    AppIdentity& id,
    bool installedMatch,
    bool fullscreen,
    bool sustainedHighGpu);

} // namespace ny::infra::mac::app
