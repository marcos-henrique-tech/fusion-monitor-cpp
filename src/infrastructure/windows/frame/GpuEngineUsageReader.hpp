#pragma once
/**
 * @file GpuEngineUsageReader.hpp
 * @author Marcos Henrique
 * @date 30/11/2026
 * @brief Uso de GPU por processo pelos contadores PDH "GPU Engine" (os mesmos do
 *        Gerenciador de Tarefas), somando SÓ os motores 3D e Compute.
 *
 * Instâncias: "pid_<PID>_luid_..._phys_N_eng_N_engtype_<Tipo>". Entram os tipos 3D,
 * "High Priority 3D", "Compute N", "High Priority Compute" e "Graphics N" (motor 3D da
 * NVIDIA). Ficam de fora VideoDecode/VideoEncode/Video Codec/Video Processing/JPEG,
 * Copy, Timer, Security, True Audio: um vídeo 4K enche os motores de vídeo, não o 3D.
 * Soma por PID (todas as instâncias/adaptadores), limitada a 100%.
 * Não exige administrador.
 */
#ifndef NY_FUSION_MONITOR_GPUENGINEUSAGEREADER_HPP
#define NY_FUSION_MONITOR_GPUENGINEUSAGEREADER_HPP

#include <cstdint>
#include <string>
#include <unordered_map>

namespace ny::infra::windows::frame {

class GpuEngineUsageReader final {
public:
    GpuEngineUsageReader();
    ~GpuEngineUsageReader();

    GpuEngineUsageReader(const GpuEngineUsageReader&) = delete;
    GpuEngineUsageReader& operator=(const GpuEngineUsageReader&) = delete;

    [[nodiscard]] bool available() const { return m_query != nullptr; }
    [[nodiscard]] const std::string& error() const { return m_error; }

    /// Coleta e retorna PID → % de uso 3D+Compute desde a coleta anterior.
    /// Primeira chamada (ou falha): mapa vazio.
    bool read(std::unordered_map<std::uint32_t, double>& out);

    /// Exposto para teste: true se o tipo de motor (texto após "engtype_") conta.
    [[nodiscard]] static bool isRenderEngineType(const wchar_t* engType);

private:
    void* m_query{nullptr};     // PDH_HQUERY
    void* m_counter{nullptr};   // PDH_HCOUNTER
    std::string m_error;
    bool m_primed{false};
};

} // namespace ny::infra::windows::frame

#endif // NY_FUSION_MONITOR_GPUENGINEUSAGEREADER_HPP
