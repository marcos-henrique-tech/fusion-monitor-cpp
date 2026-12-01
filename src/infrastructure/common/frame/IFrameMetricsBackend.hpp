#pragma once
/**
 * @file IFrameMetricsBackend.hpp
 * @author Marcos Henrique
 * @date 29/11/2026
 * @brief Interface de backend de métricas de frame (FPS / frametime / API gráfica),
 *        independente de Qt e de plataforma.
 *
 * Implementações:
 *   - Windows: PresentMonFrameBackend (Intel PresentMon/PresentData, ETW em processo,
 *     sem serviço). Requer administrador ou o grupo "Usuários de log de desempenho".
 *   - Linux:   o caminho legado (hook LD_PRELOAD + XCB Present) continua dentro do
 *     FrameMetricsService (depende de Qt/XCB); a fábrica retorna nullptr.
 */
#ifndef NY_FUSION_MONITOR_IFRAMEMETRICSBACKEND_HPP
#define NY_FUSION_MONITOR_IFRAMEMETRICSBACKEND_HPP

#include "common/frame/FrameTargetPolicy.hpp"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>

namespace ny::infra::common::frame {

enum class FrameBackendState {
    Stopped,       ///< ainda não iniciado / parado
    Running,       ///< coletando
    AccessDenied,  ///< sem privilégio (ETW): valores vazios, motivo em statusMessage()
    Unavailable,   ///< backend não compilado / não suportado
    Error          ///< falha ao iniciar (motivo em statusMessage())
};

/** Janela mais recente (~1 s) de métricas de um processo. */
struct FrameMetricsSample final {
    std::uint32_t processId{0};
    std::string   processName;                ///< nome do executável (ex.: "game.exe")
    std::optional<double> fps;                ///< presents/s; 0 = processo parou de apresentar
    std::optional<double> frameTimeMs;        ///< média do intervalo entre presents (ms)
    std::optional<double> frameTimeP99Ms;     ///< 99º percentil do intervalo (1% low = 1000/p99)
    std::optional<double> frameTimeMaxMs;     ///< maior intervalo da janela
    std::uint32_t framesInWindow{0};
    std::string   graphicsApi;                ///< "Direct3D 12", "Vulkan", ...
    std::string   presentMode;                ///< "Hardware: Independent Flip", ...
    /// Por que este processo foi escolhido: "jogo detectado", "tela cheia",
    /// "lista de permitidos", "primeiro plano + GPU".
    std::string   selectionReason;
};

class IFrameMetricsBackend {
public:
    virtual ~IFrameMetricsBackend() = default;

    /// Inicia a coleta (idempotente). false = não iniciou; ver state()/statusMessage().
    virtual bool start() = 0;
    virtual void stop() = 0;

    /// Processo alvo (preferido). 0 = automático, segundo FrameTargetPolicy: apps da lista
    /// de permitidos; jogos em tela cheia / flip independente; ou o app em primeiro plano
    /// com uso de GPU 3D/Compute sustentado. Nunca DWM, shell do Windows, nós mesmos nem a
    /// lista de bloqueados (navegadores, webviews, players de vídeo). O alvo explícito
    /// também é ignorado se estiver na lista de bloqueados (e não na de permitidos).
    /// Sem candidato, sample() retorna nullopt (FPS/API ausentes).
    /// Se o alvo não apresenta há alguns segundos, sample() usa o automático e informa
    /// o processo realmente medido em FrameMetricsSample::processId/processName.
    virtual void setTargetProcess(std::uint32_t pid) = 0;

    /// Regras de escolha do processo medido (listas e limiar de GPU). Sem efeito em
    /// backends que não escolhem alvo sozinhos.
    virtual void setTargetPolicy(const FrameTargetPolicy& policy) { (void)policy; }

    /// Métricas da janela mais recente; nullopt quando não há processo/dados.
    [[nodiscard]] virtual std::optional<FrameMetricsSample> sample() = 0;

    [[nodiscard]] virtual FrameBackendState state() const = 0;
    [[nodiscard]] virtual std::string statusMessage() const = 0;
    [[nodiscard]] virtual std::string name() const = 0;
};

/// Backend da plataforma atual, ou nullptr quando não há (Linux usa o caminho legado).
[[nodiscard]] std::unique_ptr<IFrameMetricsBackend> createPlatformFrameMetricsBackend();

} // namespace ny::infra::common::frame

#endif // NY_FUSION_MONITOR_IFRAMEMETRICSBACKEND_HPP
