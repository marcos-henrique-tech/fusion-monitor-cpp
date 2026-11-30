#pragma once
/**
 * @file FpsTargetSettings.hpp
 * @author Marcos Henrique
 * @date 30/11/2026
 * @brief Configuração de quais processos têm o FPS medido (QSettings, grupo "fps").
 *
 * Chaves em QSettings("Nyfari", "NyFusionMonitor"):
 *   fps/allowlist            QStringList  apps sempre medidos (padrão: apps 3D/criação)
 *   fps/denylist             QStringList  apps nunca medidos (padrão: navegadores, players)
 *   fps/gpuThresholdPercent  int          uso 3D+Compute mínimo para os demais (padrão 15)
 * Chave ausente = padrão. Regras completas em FrameTargetPolicy.hpp.
 */
#ifndef NY_FUSION_MONITOR_FPS_TARGET_SETTINGS_HPP
#define NY_FUSION_MONITOR_FPS_TARGET_SETTINGS_HPP

#include <QString>
#include <QStringList>

#include "common/frame/FrameTargetPolicy.hpp"

namespace ny::ui::services {

struct FpsTargetSettings final {
    QStringList allowlist;
    QStringList denylist;
    int gpuThresholdPercent{15};

    [[nodiscard]] static FpsTargetSettings defaults();
    [[nodiscard]] static FpsTargetSettings load();
    void save() const;

    [[nodiscard]] ny::infra::common::frame::FrameTargetPolicy toPolicy() const;

    /// Texto livre (vírgula, ponto e vírgula ou quebra de linha) → lista limpa.
    [[nodiscard]] static QStringList parseList(const QString& text);
};

} // namespace ny::ui::services

#endif // NY_FUSION_MONITOR_FPS_TARGET_SETTINGS_HPP
