#pragma once
/**
 * @file JsonFileMetricsPublisher.hpp
 * @author Marcos Henrique
 * @date 29/11/2026
 * @brief Publicador opcional de diagnóstico: grava o último MetricsSnapshot em
 *        um arquivo JSON (substituição atômica via arquivo temporário).
 *
 * Ativado pela variável de ambiente NY_METRICS_DUMP=<caminho>. Útil para
 * verificar a captura em segundo plano sem UI e como exemplo de IMetricsPublisher
 * para o futuro transporte do app mobile.
 */
#ifndef NY_FUSION_MONITOR_JSONFILEMETRICSPUBLISHER_HPP
#define NY_FUSION_MONITOR_JSONFILEMETRICSPUBLISHER_HPP

#include <memory>
#include <mutex>
#include <string>

#include "metrics/IMetricsPublisher.hpp"

namespace ny::application::publishers {

class JsonFileMetricsPublisher final : public ny::domain::metrics::IMetricsPublisher {
public:
    explicit JsonFileMetricsPublisher(std::string path);
    void publish(const ny::domain::metrics::MetricsSnapshot& snapshot) override;

    /// Cria o publicador se NY_METRICS_DUMP estiver definida; senão nullptr.
    [[nodiscard]] static std::shared_ptr<JsonFileMetricsPublisher> fromEnvironment();

private:
    std::string m_path;
    std::mutex  m_mutex;
};

} // namespace ny::application::publishers

#endif // NY_FUSION_MONITOR_JSONFILEMETRICSPUBLISHER_HPP
