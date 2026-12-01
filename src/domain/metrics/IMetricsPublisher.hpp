#pragma once
/**
 * @file IMetricsPublisher.hpp
 * @author Marcos Henrique
 * @date 29/11/2026
 * @brief Destino de snapshots de métricas (ex.: futuro servidor HTTP/WebSocket
 *        para o app mobile, log em arquivo, IPC). Chamado fora de qualquer lock,
 *        possivelmente em thread de trabalho: a implementação deve ser thread-safe
 *        e retornar rápido (enfileirar em vez de bloquear).
 */
#ifndef NY_FUSION_MONITOR_IMETRICSPUBLISHER_HPP
#define NY_FUSION_MONITOR_IMETRICSPUBLISHER_HPP

#include "metrics/MetricsSnapshot.hpp"

namespace ny::domain::metrics {

class IMetricsPublisher {
public:
    virtual ~IMetricsPublisher() = default;
    virtual void publish(const MetricsSnapshot& snapshot) = 0;
};

} // namespace ny::domain::metrics

#endif // NY_FUSION_MONITOR_IMETRICSPUBLISHER_HPP
