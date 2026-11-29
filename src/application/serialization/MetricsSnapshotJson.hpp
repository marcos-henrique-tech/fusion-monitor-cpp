#pragma once
/**
 * @file MetricsSnapshotJson.hpp
 * @author Marcos Henrique
 * @date 29/11/2026
 * @brief Serializa um MetricsSnapshot em JSON compacto (UTF-8), schema v1.
 *        Sem dependências (nem Qt): pronto para um futuro transporte
 *        (HTTP/WebSocket/mDNS) consumido pelo app mobile. Valores ausentes = null.
 */
#ifndef NY_FUSION_MONITOR_METRICSSNAPSHOTJSON_HPP
#define NY_FUSION_MONITOR_METRICSSNAPSHOTJSON_HPP

#include <string>

#include "metrics/MetricsSnapshot.hpp"

namespace ny::application::serialization {

[[nodiscard]] std::string toJson(const ny::domain::metrics::MetricsSnapshot& snapshot);

} // namespace ny::application::serialization

#endif // NY_FUSION_MONITOR_METRICSSNAPSHOTJSON_HPP
