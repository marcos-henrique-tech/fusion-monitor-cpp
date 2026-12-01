/**
 * @file PresentMonFrameBackend.cpp
 * @author Marcos Henrique
 * @date 29/11/2026
 *
 * Fluxo (igual ao console do PresentMon, sem serviço):
 *   PMTraceSession::Start(nullptr, nome)  → sessão ETW realtime
 *   thread ETW:   ProcessTrace()          → PMTraceConsumer monta PresentEvents
 *   thread pump:  DequeuePresentEvents()  a cada 100 ms → janela por PID
 *   thread pump:  a cada ~1 s, uso de GPU 3D+Compute por PID (PDH "GPU Engine")
 *   sample():     FPS/frametime da janela de 1 s do PID escolhido (FrameTargetPolicy)
 */
#include "windows/frame/PresentMonFrameBackend.hpp"
#include "windows/frame/ProcessGraphicsApiDetector.hpp"
#include "windows/frame/GpuEngineUsageReader.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#  define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#  define NOMINMAX
#endif
#include <windows.h>
#include <evntrace.h>
#include <tlhelp32.h>

#include "PresentMonTraceConsumer.hpp"
#include "PresentMonTraceSession.hpp"

#include "ny/log/Logger.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace ny::infra::windows::frame {

using ny::infra::common::frame::FrameBackendState;
using ny::infra::common::frame::FrameMetricsSample;

namespace {

constexpr wchar_t kSessionName[] = L"NyFusionMonitor_PresentMon";
constexpr const char* kTag = "PresentMon";
// Os PresentEvents chegam com ~1-2 s de atraso (buffers ETW + rastreio até a tela),
// então a janela de 1 s termina no present mais novo recebido, e o processo só é
// considerado parado (FPS 0) após kStaleSeconds sem presents novos.
constexpr uint64_t kStaleSeconds = 3;

std::string presentModeName(PresentMode mode)
{
    switch (mode) {
    case PresentMode::Hardware_Legacy_Flip:                 return "Hardware: Legacy Flip";
    case PresentMode::Hardware_Legacy_Copy_To_Front_Buffer: return "Hardware: Legacy Copy to front buffer";
    case PresentMode::Hardware_Independent_Flip:            return "Hardware: Independent Flip";
    case PresentMode::Composed_Flip:                        return "Composed: Flip";
    case PresentMode::Composed_Copy_GPU_GDI:                return "Composed: Copy with GPU GDI";
    case PresentMode::Composed_Copy_CPU_GDI:                return "Composed: Copy with CPU GDI";
    case PresentMode::Hardware_Composed_Independent_Flip:   return "Hardware Composed: Independent Flip";
    default:                                                return {};
    }
}

PresentRuntimeHint toHint(Runtime runtime)
{
    switch (runtime) {
    case Runtime::DXGI: return PresentRuntimeHint::Dxgi;
    case Runtime::D3D9: return PresentRuntimeHint::D3D9;
    case Runtime::Other: return PresentRuntimeHint::Other;
    default: return PresentRuntimeHint::Unknown;
    }
}

// Processos do Windows/shell que apresentam o tempo todo (o dwm.exe compõe a área de
// trabalho na taxa do monitor) e nunca são o "jogo". Comparação sem maiúsculas.
constexpr std::array<const wchar_t*, 14> kShellProcesses = {
    L"dwm.exe", L"explorer.exe", L"ShellExperienceHost.exe", L"StartMenuExperienceHost.exe",
    L"SearchHost.exe", L"SearchApp.exe", L"TextInputHost.exe", L"LockApp.exe",
    L"ApplicationFrameHost.exe", L"ShellHost.exe", L"csrss.exe", L"winlogon.exe",
    L"LogonUI.exe", L"ctfmon.exe",
};

bool isShellProcessName(const std::wstring& image)
{
    if (image.empty()) return false;
    return std::any_of(kShellProcesses.begin(), kShellProcesses.end(),
                       [&](const wchar_t* n) { return _wcsicmp(image.c_str(), n) == 0; });
}

// Modos em que o processo é dono da tela (tela cheia / flip independente). Janelas em
// segundo plano (CEF/Chromium de launchers, Discord, navegador) ficam em "Composed: *".
bool isFullscreenPresentMode(PresentMode mode)
{
    switch (mode) {
    case PresentMode::Hardware_Legacy_Flip:
    case PresentMode::Hardware_Legacy_Copy_To_Front_Buffer:
    case PresentMode::Hardware_Independent_Flip:
    case PresentMode::Hardware_Composed_Independent_Flip:
        return true;
    default:
        return false;
    }
}

uint64_t qpcNow()
{
    LARGE_INTEGER t{};
    QueryPerformanceCounter(&t);
    return static_cast<uint64_t>(t.QuadPart);
}

std::string toUtf8(const std::wstring& w)
{
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<size_t>(std::max(n, 0)), '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), out.data(), n, nullptr, nullptr);
    return out;
}

constexpr const char* kReasonTarget     = "jogo detectado";
constexpr const char* kReasonFullscreen = "tela cheia";
constexpr const char* kReasonAllowlist  = "lista de permitidos";
constexpr const char* kReasonGpu        = "primeiro plano + GPU";

std::string accessDeniedMessage()
{
    return "acesso negado à sessão ETW: FPS/frametime indisponíveis. Execute o Fusion Monitor "
           "como administrador ou adicione o usuário ao grupo \"Usuários de log de desempenho\" "
           "(Performance Log Users) e faça logoff/logon.";
}

} // namespace

struct PresentMonFrameBackend::Impl {
    struct ProcessWindow {
        std::deque<uint64_t> presentQpc;   // PresentStartTime dos últimos ~2 s
        uint64_t lastQpc{0};
        Runtime runtime{Runtime::Other};
        PresentMode presentMode{PresentMode::Unknown};
    };

    // Uso de GPU 3D+Compute e histerese por PID (ver FrameTargetPolicy).
    struct GpuState {
        double   usage{0.0};
        uint64_t aboveSinceQpc{0};
        uint64_t belowSinceQpc{0};
        bool     qualified{false};
    };

    enum class Listed { None, Allow, Deny };

    struct ApiCacheEntry {
        GraphicsModules modules;
        std::string imageName;
        uint64_t scannedAtQpc{0};
    };

    std::unique_ptr<PMTraceConsumer> consumer;
    std::unique_ptr<PMTraceSession>  session;
    std::thread traceThread;
    std::thread pumpThread;
    std::atomic<bool> pumpRunning{false};
    std::mutex pumpWakeMutex;
    std::condition_variable pumpWake;

    mutable std::mutex mutex;   // protege tudo abaixo
    FrameBackendState state{FrameBackendState::Stopped};
    std::string status{"parado"};
    uint64_t qpcFrequency{1};
    std::uint32_t targetPid{0};
    std::unordered_map<uint32_t, ProcessWindow> windows;
    std::unordered_map<uint32_t, ApiCacheEntry> apiCache;
    std::uint32_t dwmPid{0};
    std::uint32_t selfPid{GetCurrentProcessId()};
    // Nome do executável por PID via Toolhelp (funciona até para processos protegidos como
    // o dwm.exe, que OpenProcess nega). Atualizado no máximo 1x/s quando surge PID novo.
    std::unordered_map<uint32_t, std::wstring> imageNames;
    uint64_t imageNamesRefreshedQpc{0};

    ny::infra::common::frame::FrameTargetPolicy policy{[] {
        ny::infra::common::frame::FrameTargetPolicy p;
        p.allowlist = ny::infra::common::frame::defaultFpsAllowlist();
        p.denylist  = ny::infra::common::frame::defaultFpsDenylist();
        return p;
    }()};
    std::unordered_map<uint32_t, GpuState> gpu;
    std::unordered_map<uint32_t, Listed> listedCache;   // por PID; limpo ao trocar a política

    // Só a thread pump usa o leitor (PDH fora do mutex).
    std::unique_ptr<GpuEngineUsageReader> gpuReader;
    uint64_t gpuReadQpc{0};

    void pumpLoop()
    {
        std::vector<std::shared_ptr<PresentEvent>> presents;
        std::vector<ProcessEvent> processes;
        presents.reserve(4096);
        while (pumpRunning.load()) {
            {
                std::unique_lock lock(pumpWakeMutex);
                pumpWake.wait_for(lock, std::chrono::milliseconds(100), [this] { return !pumpRunning.load(); });
            }
            processes.clear();
            presents.clear();
            consumer->DequeueProcessEvents(processes);
            consumer->DequeuePresentEvents(presents);

            // Uso de GPU por processo ~1x/s (PDH pode levar dezenas de ms: fora do mutex).
            std::unordered_map<uint32_t, double> gpuUsage;
            bool gpuSampled = false;
            const uint64_t pumpNow = qpcNow();
            if (gpuReader && gpuReader->available()
                && (gpuReadQpc == 0 || pumpNow - gpuReadQpc >= qpcFrequencyRelaxed())) {
                gpuReadQpc = pumpNow;
                gpuSampled = gpuReader->read(gpuUsage);
            }

            std::lock_guard lock(mutex);
            if (gpuSampled) updateGpu(gpuUsage, pumpNow);
            for (const auto& ev : processes) {
                if (ev.IsStartEvent && !ev.ImageFileName.empty()) {
                    imageNames[ev.ProcessId] = ev.ImageFileName;
                }
                if (ev.IsStartEvent && _wcsicmp(ev.ImageFileName.c_str(), L"dwm.exe") == 0) {
                    dwmPid = ev.ProcessId;
                }
                listedCache.erase(ev.ProcessId);   // PID novo/encerrado: reclassifica
                if (!ev.IsStartEvent) {
                    windows.erase(ev.ProcessId);
                    apiCache.erase(ev.ProcessId);
                    imageNames.erase(ev.ProcessId);
                    gpu.erase(ev.ProcessId);
                }
            }
            for (const auto& p : presents) {
                if (!p || p->PresentStartTime == 0) continue;
                auto& w = windows[p->ProcessId];
                if (p->PresentStartTime <= w.lastQpc) continue;  // fora de ordem / duplicado
                w.presentQpc.push_back(p->PresentStartTime);
                w.lastQpc     = p->PresentStartTime;
                w.runtime     = p->Runtime;
                if (p->PresentMode != PresentMode::Unknown) w.presentMode = p->PresentMode;
            }
            // Poda: mantém 2 s (relativos ao present mais novo) por processo;
            // descarta processos sem present há 10 s.
            const uint64_t now = qpcNow();
            const uint64_t keep = qpcFrequency * 2;
            const uint64_t forget = qpcFrequency * 10;
            for (auto it = windows.begin(); it != windows.end();) {
                auto& dq = it->second.presentQpc;
                const uint64_t newest = it->second.lastQpc;
                while (!dq.empty() && newest > dq.front() && newest - dq.front() > keep) dq.pop_front();
                if (it->second.lastQpc != 0 && now > it->second.lastQpc && now - it->second.lastQpc > forget) {
                    it = windows.erase(it);
                } else {
                    ++it;
                }
            }
        }
    }

    // Chamado com `mutex` travado.
    const ApiCacheEntry& apiFor(uint32_t pid, uint64_t now)
    {
        auto& entry = apiCache[pid];
        if (entry.scannedAtQpc == 0 || now - entry.scannedAtQpc > qpcFrequency * 5) {
            // Mantém o último resultado válido se o processo já saiu / negou acesso.
            auto modules = scanProcessGraphicsModules(pid);
            if (modules.scanned || !entry.modules.scanned) entry.modules = modules;
            auto image = processImageName(pid);
            if (!image.empty()) entry.imageName = std::move(image);
            entry.scannedAtQpc = now;
        }
        return entry;
    }

    // Chamado com `mutex` travado.
    void refreshImageNames(uint64_t now)
    {
        imageNamesRefreshedQpc = now;
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if (snap == INVALID_HANDLE_VALUE) return;
        imageNames.clear();
        PROCESSENTRY32W pe{};
        pe.dwSize = sizeof(pe);
        for (BOOL ok = Process32FirstW(snap, &pe); ok; ok = Process32NextW(snap, &pe)) {
            imageNames[pe.th32ProcessID] = pe.szExeFile;
        }
        CloseHandle(snap);
    }

    // Lido sem mutex pela thread pump (qpcFrequency só muda antes de ela iniciar).
    uint64_t qpcFrequencyRelaxed() const { return qpcFrequency; }

    // Chamado com `mutex` travado. Nome do executável ou nullptr.
    const std::wstring* imageFor(uint32_t pid, uint64_t now)
    {
        auto it = imageNames.find(pid);
        if (it == imageNames.end()
            && (imageNamesRefreshedQpc == 0 || now - imageNamesRefreshedQpc > qpcFrequency)) {
            refreshImageNames(now);
            it = imageNames.find(pid);
        }
        return it != imageNames.end() ? &it->second : nullptr;
    }

    // Chamado com `mutex` travado. true = nunca é alvo de FPS (nós, System, DWM, shell).
    bool isIgnoredPid(uint32_t pid, uint64_t now)
    {
        if (pid == 0 || pid == 4 || pid == selfPid || pid == dwmPid) return true;
        const auto* image = imageFor(pid, now);
        return image && isShellProcessName(*image);
    }

    // Chamado com `mutex` travado. Permitidos vencem bloqueados.
    Listed listed(uint32_t pid, uint64_t now)
    {
        if (const auto it = listedCache.find(pid); it != listedCache.end()) return it->second;
        const auto* image = imageFor(pid, now);
        if (!image) return Listed::None;   // nome ainda desconhecido: não guarda em cache
        const std::string name = toUtf8(*image);
        Listed result = Listed::None;
        if (ny::infra::common::frame::matchesAnyProcessPattern(policy.allowlist, name)) {
            result = Listed::Allow;
        } else if (ny::infra::common::frame::matchesAnyProcessPattern(policy.denylist, name)) {
            result = Listed::Deny;
        }
        listedCache[pid] = result;
        return result;
    }

    // Chamado com `mutex` travado. Atualiza uso e histerese (limiar sustentado / queda).
    void updateGpu(const std::unordered_map<uint32_t, double>& usage, uint64_t now)
    {
        for (auto& [pid, st] : gpu) st.usage = 0.0;
        for (const auto& [pid, u] : usage) gpu[pid].usage = u;

        const auto ticks = [&](double seconds) {
            return static_cast<uint64_t>(std::max(0.0, seconds) * static_cast<double>(qpcFrequency));
        };
        const uint64_t sustain = ticks(policy.gpuSustainSeconds);
        const uint64_t dropAfter = ticks(policy.gpuDropSeconds);
        for (auto it = gpu.begin(); it != gpu.end();) {
            auto& st = it->second;
            if (st.usage >= policy.gpuThresholdPercent) {
                st.belowSinceQpc = 0;
                if (st.aboveSinceQpc == 0) st.aboveSinceQpc = now;
                if (!st.qualified && now - st.aboveSinceQpc >= sustain) st.qualified = true;
            } else {
                st.aboveSinceQpc = 0;
                if (st.qualified) {
                    if (st.usage < policy.gpuDropPercent) {
                        if (st.belowSinceQpc == 0) st.belowSinceQpc = now;
                        if (now - st.belowSinceQpc >= dropAfter) {
                            st.qualified = false;
                            st.belowSinceQpc = 0;
                        }
                    } else {
                        st.belowSinceQpc = 0;
                    }
                }
            }
            if (!st.qualified && st.aboveSinceQpc == 0 && st.usage <= 0.0) {
                it = gpu.erase(it);
            } else {
                ++it;
            }
        }
    }

    bool gpuQualified(uint32_t pid) const
    {
        const auto it = gpu.find(pid);
        return it != gpu.end() && it->second.qualified;
    }

    bool presenting(const ProcessWindow& w, uint64_t now) const
    {
        return w.lastQpc != 0 && !(now > w.lastQpc && now - w.lastQpc > kStaleSeconds * qpcFrequency);
    }

    // Chamado com `mutex` travado. 0 = nenhum jogo/app 3D (FPS/API ausentes).
    // `reason` recebe o motivo da escolha (ver FrameTargetPolicy).
    uint32_t autoPickPid(uint64_t now, std::string& reason)
    {
        // 1) Processo da janela em primeiro plano, se ele mesmo estiver apresentando:
        //    permitido → sempre; bloqueado → nunca; tela cheia → jogo; senão só com uso
        //    de GPU 3D/Compute sustentado (vídeo/navegador ficam de fora pela lista e
        //    porque decodificação de vídeo não conta como 3D).
        DWORD foregroundPid = 0;
        if (HWND fg = GetForegroundWindow()) {
            GetWindowThreadProcessId(fg, &foregroundPid);
        }
        if (foregroundPid != 0 && !isIgnoredPid(foregroundPid, now)) {
            const auto it = windows.find(foregroundPid);
            if (it != windows.end() && presenting(it->second, now)) {
                const Listed l = listed(foregroundPid, now);
                if (l == Listed::Allow) { reason = kReasonAllowlist; return foregroundPid; }
                if (l != Listed::Deny) {
                    if (isFullscreenPresentMode(it->second.presentMode)) { reason = kReasonFullscreen; return foregroundPid; }
                    if (gpuQualified(foregroundPid)) { reason = kReasonGpu; return foregroundPid; }
                }
            }
        }

        // 2) Senão, um processo em tela cheia / flip independente (ex.: jogo em outro
        //    monitor ou com o foco em outra janela) ou da lista de permitidos, o que mais
        //    apresenta. Bloqueados nunca (vídeo em tela cheia no navegador também é
        //    "Hardware: Independent Flip"); renderizadores compostos em segundo plano
        //    (CEF de launchers, Discord...) também não.
        uint32_t best = 0;
        size_t bestCount = 0;
        const char* bestReason = nullptr;
        for (const auto& [pid, w] : windows) {
            if (!presenting(w, now) || isIgnoredPid(pid, now)) continue;
            const Listed l = listed(pid, now);
            if (l == Listed::Deny) continue;
            if (l != Listed::Allow && !isFullscreenPresentMode(w.presentMode)) continue;
            size_t recent = 0;
            for (auto it = w.presentQpc.rbegin(); it != w.presentQpc.rend(); ++it) {
                if (w.lastQpc - *it > qpcFrequency) break;
                ++recent;
            }
            if (recent > bestCount) {
                bestCount = recent;
                best = pid;
                bestReason = l == Listed::Allow ? kReasonAllowlist : kReasonFullscreen;
            }
        }
        if (best != 0) reason = bestReason;
        return best;
    }
};

PresentMonFrameBackend::PresentMonFrameBackend() : m_impl(std::make_unique<Impl>()) {}

PresentMonFrameBackend::~PresentMonFrameBackend()
{
    stop();
}

bool PresentMonFrameBackend::start()
{
    auto& d = *m_impl;
    {
        std::lock_guard lock(d.mutex);
        if (d.state == FrameBackendState::Running) return true;
    }

    auto consumer = std::make_unique<PMTraceConsumer>();
    consumer->mTrackDisplay = true;   // present mode / estado final
    consumer->mTrackGPU     = false;
    consumer->mTrackInput   = false;

    auto session = std::make_unique<PMTraceSession>();
    session->mPMConsumer = consumer.get();

    ULONG status = ERROR_SUCCESS;
    try {
        status = session->Start(nullptr, kSessionName);
        if (status == ERROR_ALREADY_EXISTS) {
            // Sessão órfã nossa (ex.: crash anterior): para e tenta de novo.
            ny::log::Logger::log(ny::log::Level::Info, kTag, "sessão ETW anterior encontrada; reiniciando");
            StopNamedTraceSession(kSessionName);
            status = session->Start(nullptr, kSessionName);
        }
    } catch (const std::exception& ex) {
        std::lock_guard lock(d.mutex);
        d.state  = FrameBackendState::Error;
        d.status = std::string("exceção ao iniciar a sessão ETW: ") + ex.what();
        ny::log::Logger::log(ny::log::Level::Warn, kTag, d.status);
        return false;
    }

    if (status != ERROR_SUCCESS) {
        std::lock_guard lock(d.mutex);
        if (status == ERROR_ACCESS_DENIED) {
            d.state  = FrameBackendState::AccessDenied;
            d.status = accessDeniedMessage();
        } else {
            d.state  = FrameBackendState::Error;
            d.status = "falha ao iniciar a sessão ETW (StartTrace/EnableTrace), código Win32 "
                     + std::to_string(status);
        }
        ny::log::Logger::log(ny::log::Level::Warn, kTag, d.status);
        return false;
    }

    if (consumer->mDeferralTimeLimit == 0) {
        consumer->mDeferralTimeLimit = static_cast<uint64_t>(session->mTimestampFrequency.QuadPart) * 2;
    }

    {
        std::lock_guard lock(d.mutex);
        d.qpcFrequency = static_cast<uint64_t>(std::max<LONGLONG>(session->mTimestampFrequency.QuadPart, 1));
        d.windows.clear();
        d.apiCache.clear();
        d.state  = FrameBackendState::Running;
        d.status = "sessão ETW realtime ativa (PresentData, sem serviço)";
    }

    d.consumer = std::move(consumer);
    d.session  = std::move(session);

    PMTraceSession* sessionPtr = d.session.get();
    d.traceThread = std::thread([sessionPtr]() {
        SetThreadDescription(GetCurrentThread(), L"ny-presentmon-etw");
        ProcessTrace(&sessionPtr->mTraceHandle, 1, nullptr, nullptr);
    });

    if (!d.gpuReader) {
        d.gpuReader = std::make_unique<GpuEngineUsageReader>();
        if (d.gpuReader->available()) {
            ny::log::Logger::log(ny::log::Level::Info, kTag,
                                 "uso de GPU por processo via PDH \"GPU Engine\" (3D+Compute)");
        } else {
            ny::log::Logger::log(ny::log::Level::Warn, kTag,
                                 "sem uso de GPU por processo (" + d.gpuReader->error()
                                 + "): apps fora das listas só contam em tela cheia");
        }
    }
    d.gpuReadQpc = 0;

    d.pumpRunning = true;
    d.pumpThread = std::thread([&d]() {
        SetThreadDescription(GetCurrentThread(), L"ny-presentmon-pump");
        d.pumpLoop();
    });

    ny::log::Logger::log(ny::log::Level::Info, kTag, "captura de FPS/frametime iniciada (ETW realtime em processo)");
    return true;
}

void PresentMonFrameBackend::stop()
{
    auto& d = *m_impl;
    if (d.pumpRunning.exchange(false)) {
        d.pumpWake.notify_all();
    }
    if (d.pumpThread.joinable()) d.pumpThread.join();

    if (d.session) {
        d.session->Stop();  // fecha o trace → ProcessTrace() retorna
    }
    if (d.traceThread.joinable()) d.traceThread.join();
    d.session.reset();
    d.consumer.reset();

    std::lock_guard lock(d.mutex);
    if (d.state == FrameBackendState::Running) {
        d.state  = FrameBackendState::Stopped;
        d.status = "parado";
    }
    d.windows.clear();
    d.apiCache.clear();
    d.gpu.clear();
}

void PresentMonFrameBackend::setTargetProcess(std::uint32_t pid)
{
    std::lock_guard lock(m_impl->mutex);
    m_impl->targetPid = pid;
}

void PresentMonFrameBackend::setTargetPolicy(const ny::infra::common::frame::FrameTargetPolicy& policy)
{
    using ny::infra::common::frame::normalizeProcessPattern;
    auto normalized = policy;
    for (auto* list : {&normalized.allowlist, &normalized.denylist}) {
        std::vector<std::string> out;
        for (const auto& p : *list) {
            if (auto n = normalizeProcessPattern(p); !n.empty()) out.push_back(std::move(n));
        }
        *list = std::move(out);
    }
    normalized.gpuThresholdPercent = std::clamp(normalized.gpuThresholdPercent, 1.0, 100.0);
    normalized.gpuDropPercent = std::clamp(normalized.gpuDropPercent, 0.0, normalized.gpuThresholdPercent);

    std::lock_guard lock(m_impl->mutex);
    m_impl->policy = std::move(normalized);
    m_impl->listedCache.clear();
    for (auto& [pid, st] : m_impl->gpu) {   // novo limiar: recomeça a contagem
        st.aboveSinceQpc = 0;
        st.belowSinceQpc = 0;
        st.qualified = false;
    }
}

std::optional<FrameMetricsSample> PresentMonFrameBackend::sample()
{
    auto& d = *m_impl;
    std::lock_guard lock(d.mutex);
    if (d.state != FrameBackendState::Running) return std::nullopt;

    const uint64_t now = qpcNow();
    // Alvo preferido: se o processo alvo não apresenta nada há kStaleSeconds (ex.: detecção
    // de jogo apontou um processo auxiliar, jogo minimizado/carregando), cai no automático.
    // O alvo explícito também respeita a lista de bloqueados (permitidos vencem).
    uint32_t pid = d.targetPid;
    std::string reason;
    if (pid != 0) {
        const bool blocked = d.isIgnoredPid(pid, now) || d.listed(pid, now) == Impl::Listed::Deny;
        const auto t = d.windows.find(pid);
        const bool idle = t == d.windows.end() || t->second.lastQpc == 0
                       || (now > t->second.lastQpc && now - t->second.lastQpc > kStaleSeconds * d.qpcFrequency);
        reason = kReasonTarget;
        if (blocked || idle) {
            if (const uint32_t alt = d.autoPickPid(now, reason); alt != 0) pid = alt;
            else if (blocked) pid = 0;
        }
    } else {
        pid = d.autoPickPid(now, reason);
    }
    if (pid == 0) return std::nullopt;

    FrameMetricsSample s;
    s.processId = pid;
    s.selectionReason = reason;
    const auto& api = d.apiFor(pid, now);
    s.processName = api.imageName;

    const auto it = d.windows.find(pid);
    if (it == d.windows.end() || it->second.presentQpc.empty()) {
        // Processo ainda não apresentou nada (ou não apresenta: ex. OpenCL).
        s.graphicsApi = describeGraphicsApi(api.modules, PresentRuntimeHint::Unknown);
        return s;
    }

    const auto& w = it->second;
    s.graphicsApi = describeGraphicsApi(api.modules, toHint(w.runtime));
    s.presentMode = presentModeName(w.presentMode);

    if (now > w.lastQpc && now - w.lastQpc > kStaleSeconds * d.qpcFrequency) {
        s.fps = 0.0;  // parou de apresentar (minimizado, loading travado...)
        return s;
    }

    // Janela de 1 s terminando no present mais novo.
    std::vector<uint64_t> recent;
    for (auto q : w.presentQpc) {
        if (w.lastQpc - q <= d.qpcFrequency) recent.push_back(q);
    }
    s.framesInWindow = static_cast<std::uint32_t>(recent.size());
    if (recent.size() < 2) {
        return s;     // dados insuficientes
    }

    std::vector<double> deltasMs;
    deltasMs.reserve(recent.size() - 1);
    for (size_t i = 1; i < recent.size(); ++i) {
        deltasMs.push_back(1000.0 * static_cast<double>(recent[i] - recent[i - 1])
                           / static_cast<double>(d.qpcFrequency));
    }
    const double spanMs = 1000.0 * static_cast<double>(recent.back() - recent.front())
                          / static_cast<double>(d.qpcFrequency);
    if (spanMs <= 0.0) return s;

    const double meanMs = spanMs / static_cast<double>(deltasMs.size());
    s.frameTimeMs = meanMs;
    s.fps = 1000.0 / meanMs;
    s.frameTimeMaxMs = *std::max_element(deltasMs.begin(), deltasMs.end());

    auto sorted = deltasMs;
    const size_t idx = std::min(sorted.size() - 1,
                                static_cast<size_t>(0.99 * static_cast<double>(sorted.size() - 1) + 0.5));
    std::nth_element(sorted.begin(), sorted.begin() + static_cast<std::ptrdiff_t>(idx), sorted.end());
    s.frameTimeP99Ms = sorted[idx];
    return s;
}

FrameBackendState PresentMonFrameBackend::state() const
{
    std::lock_guard lock(m_impl->mutex);
    return m_impl->state;
}

std::string PresentMonFrameBackend::statusMessage() const
{
    std::lock_guard lock(m_impl->mutex);
    return m_impl->status;
}

std::string PresentMonFrameBackend::name() const
{
    return "PresentMon/ETW";
}

} // namespace ny::infra::windows::frame
