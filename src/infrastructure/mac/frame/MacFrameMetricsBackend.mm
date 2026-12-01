// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
#import "MacFrameMetricsBackend.hpp"

#import <AppKit/AppKit.h>
#import <CoreGraphics/CoreGraphics.h>
#import <ScreenCaptureKit/ScreenCaptureKit.h>
#import <CoreMedia/CoreMedia.h>

#include "common/frame/FrameTargetPolicy.hpp"
#include "mac/app/MacAppClassification.hpp"

#include <algorithm>
#include <cmath>
#include <unistd.h>

using ny::infra::common::frame::FrameBackendState;
using ny::infra::common::frame::FrameMetricsSample;
using ny::infra::common::frame::FrameTargetPolicy;
using ny::infra::common::frame::matchesAnyProcessPattern;

@interface NYFrameStreamSink : NSObject <SCStreamDelegate, SCStreamOutput>
@property(nonatomic, assign) ny::infra::mac::frame::MacFrameMetricsBackend* owner;
@end

@implementation NYFrameStreamSink
- (void)stream:(SCStream*)stream didOutputSampleBuffer:(CMSampleBufferRef)sampleBuffer
        ofType:(SCStreamOutputType)type
{
    (void)stream;
    if (type != SCStreamOutputTypeScreen || !sampleBuffer || !_owner) {
        return;
    }
    const CMTime ts = CMSampleBufferGetPresentationTimeStamp(sampleBuffer);
    const double sec = CMTimeGetSeconds(ts);
    if (std::isfinite(sec) && sec > 0.0) {
        _owner->onFrame(sec);
    }
}
- (void)stream:(SCStream*)stream didStopWithError:(NSError*)error
{
    (void)stream;
    (void)error;
}
@end

namespace ny::infra::mac::frame {

struct MacFrameMetricsBackend::Impl {
    NYFrameStreamSink* sink{nil};
    SCStream* stream{nil};
    dispatch_queue_t queue{nil};
    std::uint32_t streamPid{0};
    bool starting{false};
    bool permissionRequested{false};
};

static std::string nsToStd(NSString* s) {
    if (!s) return {};
    return std::string([s UTF8String] ?: "");
}


static CGFloat displayMaxY() {
    CGFloat maxY = 0;
    for (NSScreen* s in [NSScreen screens]) {
        maxY = std::max(maxY, NSMaxY(s.frame));
    }
    return maxY;
}

static NSRect cocoaRectFromCG(CGRect r) {
    return NSMakeRect(r.origin.x, displayMaxY() - r.origin.y - r.size.height,
                      r.size.width, r.size.height);
}

static NSScreen* screenContainingCocoaRect(NSRect cocoa) {
    NSScreen* best = [NSScreen mainScreen];
    CGFloat bestArea = 0;
    for (NSScreen* s in [NSScreen screens]) {
        const NSRect inter = NSIntersectionRect(s.frame, cocoa);
        const CGFloat area = inter.size.width * inter.size.height;
        if (area > bestArea) {
            bestArea = area;
            best = s;
        }
    }
    return best;
}

static int refreshRateHzForScreen(NSScreen* screen) {
    int hz = 60;
    if (screen) {
        const NSInteger maxFps = screen.maximumFramesPerSecond;
        if (maxFps >= 30) {
            hz = static_cast<int>(maxFps);
        }
    }
    if (hz < 30) hz = 60;
    if (hz > 360) hz = 360;
    return hz;
}

static CGDirectDisplayID displayIdForScreen(NSScreen* screen) {
    if (!screen) {
        return 0;
    }
    NSNumber* n = screen.deviceDescription[@"NSScreenNumber"];
    return n ? n.unsignedIntValue : 0;
}

static bool ourProcess(const std::string& name, const std::string& bundle) {
    const std::string n = ny::infra::common::frame::normalizeProcessPattern(name);
    const std::string b = ny::infra::common::frame::normalizeProcessPattern(bundle);
    if (n.find("ny_fusion_monitor") != std::string::npos) return true;
    if (n.find("nyfusionmonitor") != std::string::npos) return true;
    if (b.find("nyfari.nyfusionmonitor") != std::string::npos) return true;
    return false;
}

static std::vector<std::string> macDenylist() {
    return {
        "safari", "google chrome", "chrome", "firefox", "opera", "brave", "vivaldi",
        "finder", "preview", "mail", "terminal", "iterm2", "iterm", "alacritty",
        "clion", "idea", "code", "discord", "spotify", "slack", "telegram",
        "windowserver", "dock", "loginwindow", "systemuiserver", "control center",
        "notificationcenter", "spotlight", "grok bot",
        "qlmanage", "screenshot",
    };
}

MacFrameMetricsBackend::MacFrameMetricsBackend() {
    m_impl = new Impl();
    m_impl->queue = dispatch_queue_create("br.com.nyfari.NyFusionMonitor.frames", DISPATCH_QUEUE_SERIAL);
    m_impl->sink = [NYFrameStreamSink new];
    m_impl->sink.owner = this;
    m_policy.allowlist = ny::infra::common::frame::defaultFpsAllowlist();
    m_policy.denylist = ny::infra::common::frame::defaultFpsDenylist();
    m_status = "parado";
}

MacFrameMetricsBackend::~MacFrameMetricsBackend() {
    stop();
    if (m_impl) {
        m_impl->sink.owner = nullptr;
        m_impl->sink = nil;
        delete m_impl;
        m_impl = nullptr;
    }
}

bool MacFrameMetricsBackend::isDenied(const std::string& imageName, const std::string& bundleId,
                                      const std::string& executablePath) const {
    if (ourProcess(imageName, bundleId)) return true;
    if (matchesAnyProcessPattern(m_policy.denylist, imageName)) return true;
    if (matchesAnyProcessPattern(macDenylist(), imageName)) return true;
    if (!bundleId.empty() && matchesAnyProcessPattern(m_policy.denylist, bundleId)) return true;
    ny::infra::mac::app::AppIdentity id;
    id.bundleId = bundleId;
    id.processName = imageName;
    id.executablePath = executablePath;
    // Categoria não-jogo não entra aqui: a allowlist (Blender etc.) precisa
    // continuar elegível mesmo com LSApplicationCategoryType de criação.
    return ny::infra::mac::app::isDeniedNonGame(id);
}

bool MacFrameMetricsBackend::isAllowed(const std::string& imageName, const std::string& bundleId) const {
    if (matchesAnyProcessPattern(m_policy.allowlist, imageName)) return true;
    if (!bundleId.empty() && matchesAnyProcessPattern(m_policy.allowlist, bundleId)) return true;
    return false;
}

bool MacFrameMetricsBackend::start() {
    std::lock_guard<std::mutex> lock(m_mu);
    if (m_state == FrameBackendState::Running) {
        return true;
    }
    if (@available(macOS 12.3, *)) {
        // Não pede a permissão aqui: o diálogo só aparece quando houver um
        // alvo elegível em sample() (jogo / tela cheia / allowlist).
        if (CGPreflightScreenCaptureAccess()) {
            m_state = FrameBackendState::Running;
            m_status = "captura pronta (ScreenCaptureKit); à espera de um jogo/app 3D em primeiro plano";
        } else {
            m_state = FrameBackendState::Running;
            m_status = "à espera de um jogo/app 3D; a permissão de Gravação da Tela "
                       "será pedida quando houver um alvo elegível";
        }
        return true;
    }
    m_state = FrameBackendState::Unavailable;
    m_status = "ScreenCaptureKit requer macOS 12.3 ou mais recente";
    return false;
}

void MacFrameMetricsBackend::stop() {
    SCStream* stream = nil;
    {
        std::lock_guard<std::mutex> lock(m_mu);
        if (m_impl) {
            stream = m_impl->stream;
            m_impl->stream = nil;
            m_impl->streamPid = 0;
        }
        m_frameTs.clear();
        m_activePid = 0;
        m_activeName.clear();
        if (m_state == FrameBackendState::Running) {
            m_state = FrameBackendState::Stopped;
            m_status = "parado";
        }
    }
    if (stream) {
        [stream stopCaptureWithCompletionHandler:^(__unused NSError* error) {}];
    }
}

void MacFrameMetricsBackend::setTargetProcess(std::uint32_t pid) {
    std::lock_guard<std::mutex> lock(m_mu);
    m_requestedPid = pid;
}

void MacFrameMetricsBackend::setTargetPolicy(const FrameTargetPolicy& policy) {
    std::lock_guard<std::mutex> lock(m_mu);
    m_policy = policy;
}

void MacFrameMetricsBackend::onFrame(double timestampSeconds) {
    std::lock_guard<std::mutex> lock(m_mu);
    m_frameTs.push_back(timestampSeconds);
    // Mantém ~2 s de história.
    while (m_frameTs.size() > 400) {
        m_frameTs.erase(m_frameTs.begin());
    }
    if (m_frameTs.size() >= 2) {
        const double oldest = m_frameTs.front();
        const double cutoff = timestampSeconds - 2.0;
        if (oldest < cutoff) {
            auto it = std::lower_bound(m_frameTs.begin(), m_frameTs.end(), cutoff);
            m_frameTs.erase(m_frameTs.begin(), it);
        }
    }
}

void MacFrameMetricsBackend::refreshTargetLocked() {
    // Chamado com o mutex preso; operações ObjC de captura são assíncronas e
    // só trocam m_impl->stream no completion.
}

std::optional<FrameMetricsSample> MacFrameMetricsBackend::sample() {
    if (@available(macOS 12.3, *)) {
        std::uint32_t requested = 0;
        FrameTargetPolicy policy;
        {
            std::lock_guard<std::mutex> lock(m_mu);
            if (m_state != FrameBackendState::Running
                && m_state != FrameBackendState::AccessDenied) {
                return std::nullopt;
            }
            requested = m_requestedPid;
            policy = m_policy;
        }

        NSRunningApplication* front = [[NSWorkspace sharedWorkspace] frontmostApplication];
        const pid_t frontPid = front ? front.processIdentifier : 0;
        const std::string frontName = front ? nsToStd(front.localizedName) : std::string{};
        const std::string frontExe = front && front.executableURL
            ? nsToStd(front.executableURL.lastPathComponent) : frontName;
        const std::string frontPath = front && front.executableURL
            ? nsToStd(front.executableURL.path) : std::string{};
        const std::string frontBundle = front ? nsToStd(front.bundleIdentifier) : std::string{};
        const std::string matchName = !frontExe.empty() ? frontExe : frontName;

        bool eligible = false;
        std::string reason;
        const bool denied = isDenied(matchName, frontBundle, frontPath)
            || isDenied(frontName, frontBundle, frontPath);
        const bool allowed = isAllowed(matchName, frontBundle) || isAllowed(frontName, frontBundle);

        bool fullscreen = false;
        if (front && !denied) {
            CFArrayRef list = CGWindowListCopyWindowInfo(kCGWindowListOptionOnScreenOnly, kCGNullWindowID);
            if (list) {
                const CFIndex n = CFArrayGetCount(list);
                for (CFIndex i = 0; i < n; ++i) {
                    CFDictionaryRef d = static_cast<CFDictionaryRef>(CFArrayGetValueAtIndex(list, i));
                    CFNumberRef owner = static_cast<CFNumberRef>(CFDictionaryGetValue(d, kCGWindowOwnerPID));
                    int pid = 0;
                    if (owner) CFNumberGetValue(owner, kCFNumberIntType, &pid);
                    if (pid != static_cast<int>(frontPid)) continue;
                    CFDictionaryRef b = static_cast<CFDictionaryRef>(CFDictionaryGetValue(d, kCGWindowBounds));
                    if (!b) continue;
                    CGRect r{};
                    CGRectMakeWithDictionaryRepresentation(b, &r);
                    NSScreen* screen = screenContainingCocoaRect(cocoaRectFromCG(r));
                    const NSRect sv = screen ? screen.frame : NSMakeRect(0, 0, 0, 0);
                    const NSRect cocoa = cocoaRectFromCG(r);
                    if (sv.size.width > 0 && sv.size.height > 0
                        && cocoa.size.width >= sv.size.width * 0.95
                        && cocoa.size.height >= sv.size.height * 0.90) {
                        fullscreen = true;
                        break;
                    }
                }
                CFRelease(list);
            }
        }

        ny::infra::mac::app::AppIdentity frontId;
        frontId.bundleId = frontBundle;
        frontId.processName = matchName;
        frontId.executablePath = frontPath;
        ny::infra::mac::app::resolveBundleMetadata(frontId);
        const bool gameCategory = ny::infra::mac::app::isGameCategory(frontId.category);
        const bool gamePath = ny::infra::mac::app::isGameInstallPath(frontPath);

        (void)fullscreen;
        if (denied) {
            eligible = false;
        } else if (allowed) {
            eligible = true;
            reason = "lista de permitidos";
        } else if (gameCategory || gamePath) {
            eligible = true;
            reason = gameCategory ? "categoria de jogo" : "pasta de jogos";
        } else if (requested > 0 && static_cast<pid_t>(requested) == frontPid && !denied) {
            eligible = true;
            reason = "alvo explícito em primeiro plano";
        } else {
            // Tela cheia sozinha não basta: IDEs e utilitários maximizados
            // casavam com a heurística antiga e viravam alvo de FPS.
            eligible = false;
        }

        // (Re)configura o stream se o PID mudou.
        std::uint32_t wantPid = eligible ? static_cast<std::uint32_t>(frontPid) : 0;
        SCStream* toStop = nil;
        {
            std::lock_guard<std::mutex> lock(m_mu);
            if (m_impl && m_impl->streamPid != wantPid) {
                toStop = m_impl->stream;
                m_impl->stream = nil;
                m_impl->streamPid = 0;
                m_impl->starting = false;
                m_frameTs.clear();
            }
            m_activePid = wantPid;
            m_activeName = eligible ? (frontName.empty() ? matchName : frontName) : std::string{};
            m_selectionReason = eligible ? reason : std::string{};
        }
        if (toStop) {
            [toStop stopCaptureWithCompletionHandler:^(__unused NSError* error) {}];
        }

        if (eligible && wantPid != 0) {
            if (@available(macOS 12.3, *)) {
                if (!CGPreflightScreenCaptureAccess()) {
                    bool shouldAsk = false;
                    {
                        std::lock_guard<std::mutex> lock(m_mu);
                        shouldAsk = m_impl && !m_impl->permissionRequested;
                        if (shouldAsk) m_impl->permissionRequested = true;
                    }
                    if (shouldAsk) {
                        CGRequestScreenCaptureAccess();
                    }
                    if (!CGPreflightScreenCaptureAccess()) {
                        std::lock_guard<std::mutex> lock(m_mu);
                        m_state = FrameBackendState::AccessDenied;
                        m_status = "precisa da permissão de Gravação da Tela "
                                   "(Ajustes do Sistema > Privacidade e Segurança > Gravação da Tela). "
                                   "Autorize o NyFusion Monitor e volte a abrir o app.";
                        return std::nullopt;
                    }
                    std::lock_guard<std::mutex> lock(m_mu);
                    m_state = FrameBackendState::Running;
                    m_status = "captura pronta (ScreenCaptureKit); permissão concedida";
                } else if (m_state == FrameBackendState::AccessDenied) {
                    std::lock_guard<std::mutex> lock(m_mu);
                    m_state = FrameBackendState::Running;
                    m_status = "captura pronta (ScreenCaptureKit); permissão concedida";
                }
            }
        }

        bool needStart = false;
        {
            std::lock_guard<std::mutex> lock(m_mu);
            needStart = (wantPid != 0 && m_impl && m_impl->stream == nil && !m_impl->starting);
            if (needStart) m_impl->starting = true;
        }
        if (needStart && wantPid != 0) {
            const pid_t capturePid = static_cast<pid_t>(wantPid);
            [SCShareableContent getShareableContentWithCompletionHandler:^(SCShareableContent* content, NSError* error) {
                if (error || !content) {
                    return;
                }
                SCWindow* target = nil;
                CGFloat bestArea = 0;
                for (SCWindow* w in content.windows) {
                    if (w.owningApplication.processID != capturePid) continue;
                    const CGFloat area = w.frame.size.width * w.frame.size.height;
                    if (area > bestArea) {
                        bestArea = area;
                        target = w;
                    }
                }
                NSScreen* targetScreen = nil;
                if (target) {
                    targetScreen = screenContainingCocoaRect(target.frame);
                }
                if (!targetScreen) {
                    targetScreen = [NSScreen mainScreen];
                }
                const int refreshHz = refreshRateHzForScreen(targetScreen);
                const CGDirectDisplayID wantDisplay = displayIdForScreen(targetScreen);
                SCDisplay* matchedDisplay = nil;
                for (SCDisplay* d in content.displays) {
                    if (d.displayID == wantDisplay) {
                        matchedDisplay = d;
                        break;
                    }
                }
                SCContentFilter* filter = nil;
                if (target) {
                    filter = [[SCContentFilter alloc] initWithDesktopIndependentWindow:target];
                } else if (matchedDisplay) {
                    filter = [[SCContentFilter alloc] initWithDisplay:matchedDisplay
                                                     excludingWindows:@[]];
                } else if (content.displays.count > 0) {
                    filter = [[SCContentFilter alloc] initWithDisplay:content.displays.firstObject
                                                     excludingWindows:@[]];
                }
                if (!filter) return;
                SCStreamConfiguration* cfg = [SCStreamConfiguration new];
                cfg.width = 16;
                cfg.height = 16;
                cfg.showsCursor = NO;
                cfg.queueDepth = 8;
                cfg.minimumFrameInterval = CMTimeMake(1, refreshHz);
                cfg.pixelFormat = kCVPixelFormatType_32BGRA;
                NSError* addErr = nil;
                SCStream* stream = [[SCStream alloc] initWithFilter:filter configuration:cfg delegate:m_impl->sink];
                BOOL ok = [stream addStreamOutput:m_impl->sink
                                             type:SCStreamOutputTypeScreen
                              sampleHandlerQueue:m_impl->queue
                                            error:&addErr];
                if (!ok || addErr) {
                    std::lock_guard<std::mutex> lock(m_mu);
                    if (m_impl) m_impl->starting = false;
                    return;
                }
                [stream startCaptureWithCompletionHandler:^(NSError* startErr) {
                    if (startErr) {
                        return;
                    }
                    std::lock_guard<std::mutex> lock(m_mu);
                    if (m_impl && m_state == FrameBackendState::Running && m_activePid == wantPid) {
                        m_impl->stream = stream;
                        m_impl->streamPid = wantPid;
                        m_impl->starting = false;
                    } else {
                        if (m_impl) m_impl->starting = false;
                        [stream stopCaptureWithCompletionHandler:^(__unused NSError* e) {}];
                    }
                }];
            }];
        }

        std::lock_guard<std::mutex> lock(m_mu);
        if (!eligible || m_activePid == 0) {
            return std::nullopt;
        }
        // Precisa de pelo menos 2 timestamps na última janela de 1 s.
        if (m_frameTs.size() < 3) {
            FrameMetricsSample s;
            s.processId = m_activePid;
            s.processName = m_activeName;
            s.selectionReason = m_selectionReason;
            s.graphicsApi = "compositor (ScreenCaptureKit)";
            s.presentMode = "compositor macOS";
            return s; // fps vazio até haver janela
        }
        const double last = m_frameTs.back();
        const double windowSec = 1.0;
        std::vector<double> dts;
        int frames = 0;
        for (std::size_t i = 1; i < m_frameTs.size(); ++i) {
            if (m_frameTs[i] < last - windowSec) continue;
            const double dt = m_frameTs[i] - m_frameTs[i - 1];
            if (dt > 0.0005 && dt < 0.5) {
                dts.push_back(dt);
            }
            if (m_frameTs[i] >= last - windowSec) ++frames;
        }
        if (dts.empty()) {
            return std::nullopt;
        }
        const double span = std::max(0.25, last - std::max(m_frameTs.front(), last - windowSec));
        FrameMetricsSample s;
        s.processId = m_activePid;
        s.processName = m_activeName;
        s.selectionReason = m_selectionReason;
        s.fps = static_cast<double>(dts.size()) / span;
        double sum = 0;
        for (double d : dts) sum += d;
        s.frameTimeMs = (sum / static_cast<double>(dts.size())) * 1000.0;
        auto sorted = dts;
        std::sort(sorted.begin(), sorted.end());
        const auto idx = static_cast<std::size_t>(std::clamp(
            static_cast<int>(std::ceil(0.99 * static_cast<double>(sorted.size()))) - 1, 0,
            static_cast<int>(sorted.size()) - 1));
        s.frameTimeP99Ms = sorted[idx] * 1000.0;
        s.frameTimeMaxMs = sorted.back() * 1000.0;
        s.framesInWindow = static_cast<std::uint32_t>(dts.size());
        s.graphicsApi = "compositor (ScreenCaptureKit)";
        s.presentMode = "compositor macOS (limitado ao refresh do monitor)";
        return s;
    }
    return std::nullopt;
}

FrameBackendState MacFrameMetricsBackend::state() const {
    std::lock_guard<std::mutex> lock(m_mu);
    return m_state;
}

std::string MacFrameMetricsBackend::statusMessage() const {
    std::lock_guard<std::mutex> lock(m_mu);
    return m_status;
}

} // namespace ny::infra::mac::frame
