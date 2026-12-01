#pragma once
/**
 * @file FrameTargetPolicy.hpp
 * @author Marcos Henrique
 * @date 30/11/2026
 * @brief Regras de qual processo tem o FPS medido (independente de Qt e de plataforma).
 *
 * Ordem de decisão (ver docs/mobile-protocol.md §10.5):
 *   1. Nunca: sistema/shell/DWM/o próprio app.
 *   2. Lista de permitidos (apps 3D/criação conhecidos) → sempre medidos se apresentam
 *      quadros. A lista de permitidos vence a de bloqueados.
 *   3. Lista de bloqueados (navegadores, webviews, players de vídeo...) → nunca medidos,
 *      nem em tela cheia (vídeo em tela cheia no navegador vira "Hardware: Independent Flip").
 *   4. Tela cheia / flip independente ("Hardware: *") → medido (jogos).
 *   5. Demais: só se estiver em primeiro plano, apresentando E com uso de GPU 3D/Compute
 *      >= gpuThresholdPercent sustentado por gpuSustainSeconds; deixa de contar após
 *      gpuDropSeconds abaixo de gpuDropPercent (histerese).
 *
 * Padrões de nome: sem diferenciar maiúsculas, ".exe" opcional, '*' casa qualquer trecho
 * (ex.: "houdini*" casa houdinifx.exe; "*cefsubprocess" casa EACefSubProcess.exe).
 */
#ifndef NY_FUSION_MONITOR_FRAMETARGETPOLICY_HPP
#define NY_FUSION_MONITOR_FRAMETARGETPOLICY_HPP

#include <algorithm>
#include <cctype>
#include <string>
#include <string_view>
#include <vector>

namespace ny::infra::common::frame {

struct FrameTargetPolicy final {
    std::vector<std::string> allowlist;   ///< padrões sempre medidos (se apresentam quadros)
    std::vector<std::string> denylist;    ///< padrões nunca medidos
    double gpuThresholdPercent{15.0};     ///< uso 3D+Compute mínimo para apps fora das listas
    double gpuDropPercent{8.0};           ///< abaixo disso por gpuDropSeconds → deixa de contar
    double gpuSustainSeconds{2.0};
    double gpuDropSeconds{3.0};

    /// Histerese padrão: queda em ~55% do limiar (15% → ~8%).
    static double dropPercentFor(double threshold) { return std::max(1.0, threshold * 0.55); }
};

/// Apps 3D/criação que sempre contam (se apresentam quadros).
inline std::vector<std::string> defaultFpsAllowlist()
{
    return {
        "blender", "unity", "unrealeditor*", "ue4editor*", "ue5editor*", "resolve",
        "adobe premiere pro", "afterfx", "cinema 4d", "maya", "3dsmax", "houdini*",
        "adobe substance 3d painter", "adobe substance 3d designer", "substance painter",
        "substance designer", "godot*", "zbrush", "toolbag", "vegas*",
        "superposition", "heaven", "valley", "3dmark*", "furmark*",
    };
}

/// Navegadores, webviews/CEF/Electron e players de vídeo: nunca contam.
inline std::vector<std::string> defaultFpsDenylist()
{
    return {
        // navegadores
        "chrome", "msedge", "msedgewebview2", "firefox", "opera", "opera_gx", "brave",
        "vivaldi", "iexplore", "librewolf", "waterfox", "yandex",
        // CEF / Electron / webviews de launchers e apps
        "*cefsubprocess", "*webhelper", "cefsharp.browsersubprocess", "qtwebengineprocess",
        "epicwebhelper", "discord", "spotify", "slack", "ms-teams", "teams", "whatsapp",
        "telegram", "code", "wwahost", "obs64",
        // players de vídeo
        "vlc", "mpc-hc", "mpc-hc64", "mpc-be", "mpc-be64", "mpv", "potplayer*",
        "video.ui", "microsoft.media.player", "wmplayer", "kmplayer*", "smplayer",
    };
}

namespace detail {
inline std::string lowerAscii(std::string_view s)
{
    std::string out(s);
    std::transform(out.begin(), out.end(), out.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}

inline std::string stripExe(std::string s)
{
    if (s.size() > 4 && s.compare(s.size() - 4, 4, ".exe") == 0) s.resize(s.size() - 4);
    return s;
}

inline bool globMatch(std::string_view p, std::string_view s)
{
    size_t pi = 0, si = 0, star = std::string_view::npos, mark = 0;
    while (si < s.size()) {
        if (pi < p.size() && p[pi] == '*') { star = pi++; mark = si; }
        else if (pi < p.size() && p[pi] == s[si]) { ++pi; ++si; }
        else if (star != std::string_view::npos) { pi = star + 1; si = ++mark; }
        else return false;
    }
    while (pi < p.size() && p[pi] == '*') ++pi;
    return pi == p.size();
}
} // namespace detail

/// Normaliza um padrão/nome: minúsculas, sem espaços nas pontas, sem ".exe".
inline std::string normalizeProcessPattern(std::string_view raw)
{
    size_t b = 0, e = raw.size();
    while (b < e && std::isspace(static_cast<unsigned char>(raw[b]))) ++b;
    while (e > b && std::isspace(static_cast<unsigned char>(raw[e - 1]))) --e;
    return detail::stripExe(detail::lowerAscii(raw.substr(b, e - b)));
}

/// imageName: nome do executável (ex.: "Blender.exe"), em UTF-8.
inline bool matchesAnyProcessPattern(const std::vector<std::string>& patterns, std::string_view imageName)
{
    if (imageName.empty()) return false;
    const std::string name = normalizeProcessPattern(imageName);
    for (const auto& raw : patterns) {
        const std::string p = normalizeProcessPattern(raw);
        if (!p.empty() && detail::globMatch(p, name)) return true;
    }
    return false;
}

} // namespace ny::infra::common::frame

#endif // NY_FUSION_MONITOR_FRAMETARGETPOLICY_HPP
