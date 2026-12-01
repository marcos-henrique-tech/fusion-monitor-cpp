// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
#import "MacAppClassification.hpp"

#import <Foundation/Foundation.h>

#include <mutex>
#include <unordered_map>
#include <vector>

namespace ny::infra::mac::app {
namespace {

std::string nsToStd(NSString* s) {
    if (!s) {
        return {};
    }
    const char* u = [s UTF8String];
    return u ? std::string(u) : std::string{};
}

std::string toLower(std::string s) {
    for (char& c : s) {
        if (c >= 'A' && c <= 'Z') {
            c = static_cast<char>(c - 'A' + 'a');
        }
    }
    return s;
}

std::string appBundlePath(const std::string& exe) {
    const auto pos = toLower(exe).rfind(".app/");
    if (pos == std::string::npos) {
        if (exe.size() >= 4 && toLower(exe).compare(exe.size() - 4, 4, ".app") == 0) {
            return exe;
        }
        return {};
    }
    return exe.substr(0, pos + 4);
}

struct CachedMeta final {
    std::string bundleId;
    std::string category;
};

std::mutex g_mu;
std::unordered_map<std::string, CachedMeta> g_cache;

// Prefixos (com ponto final) ou ids exatos, em minúsculas.
const std::vector<std::string>& deniedBundlePrefixes() {
    static const std::vector<std::string> k = {
        "com.jetbrains.",
        "com.google.antigravity",
        "com.anysphere.",
        "com.todesktop.",
        "com.microsoft.vscode",
        "com.microsoft.edgemac",
        "com.microsoft.teams",
        "com.microsoft.outlook",
        "com.microsoft.word",
        "com.microsoft.excel",
        "com.microsoft.powerpoint",
        "com.microsoft.onedrive",
        "com.apple.activitymonitor",
        "com.apple.dt.",
        "com.apple.terminal",
        "com.apple.finder",
        "com.apple.safari",
        "com.apple.systempreferences",
        "com.apple.systemsettings",
        "com.apple.dock",
        "com.apple.loginwindow",
        "com.apple.mail",
        "com.apple.ichat",
        "com.apple.mobileimessage",
        "com.apple.mobilemessages",
        "com.apple.textedit",
        "com.apple.preview",
        "com.apple.console",
        "com.apple.diskutility",
        "com.apple.activitymonitor",
        "com.apple.calculator",
        "com.apple.instruments",
        "com.apple.dt.instruments",
        "com.google.chrome",
        "com.google.drivefs",
        "org.mozilla.firefox",
        "com.googlecode.iterm2",
        "com.github.wez.wezterm",
        "net.kovidgoyal.kitty",
        "io.alacritty",
        "com.tinyspeck.slackmacgap",
        "com.hnc.discord",
        "com.spotify.client",
        "org.telegram.desktop",
        "net.whatsapp.whatsapp",
        "us.zoom.xos",
        "com.operasoftware.",
        "company.thebrowser.",
        "br.com.nyfari.nyfusionmonitor",
        "com.nyfari.nyfusionmonitor",
        "com.apple.notes",
        "com.apple.ical",
        "com.apple.reminders",
        "com.apple.screencaptureui",
        "com.apple.screenshot",
        "dev.warp.warp-stable",
        "com.microsoft.rdc.",
        "com.vmware.",
        "com.parallels.",
        "org.virtualbox.",
    };
    return k;
}

bool bundleIsDenied(const std::string& bundleLower) {
    if (bundleLower.empty()) {
        return false;
    }
    for (const auto& prefix : deniedBundlePrefixes()) {
        if (bundleLower == prefix) {
            return true;
        }
        if (bundleLower.size() >= prefix.size()
            && bundleLower.compare(0, prefix.size(), prefix) == 0) {
            return true;
        }
    }
    return false;
}

bool nameIsDenied(const std::string& processName, const std::string& path) {
    const std::string identity = toLower(processName + " " + path);
    static const char* kNames[] = {
        "idea", "clion", "rider", "webstorm", "pycharm", "datagrip", "phpstorm",
        "goland", "rubymine", "android studio", "androidstudio", "antigravity",
        "grok bot", "grokbot", "activity monitor", "activitymonitor",
        "visual studio code", "code helper", "cursor", "xcode", "terminal",
        "iterm2", "iterm", "alacritty", "kitty", "warp", "finder", "safari",
        "google chrome", "microsoft edge", "firefox", "discord", "spotify",
        "slack", "telegram", "whatsapp", "zoom", "ny_fusion_monitor",
        "nyfusionmonitor", "windowserver", "dock", "loginwindow",
        "system settings", "system preferences",
        nullptr,
    };
    for (int i = 0; kNames[i]; ++i) {
        if (identity.find(kNames[i]) != std::string::npos) {
            // "code" sozinho é curto demais e pegaria códigos/jogos; exigimos token.
            const char* n = kNames[i];
            if (std::string(n) == "idea" || std::string(n) == "code helper" || std::string(n) == "cursor") {
                // ok, relativamente específicos
            }
            return true;
        }
    }
    // "code" como nome de processo exato (VS Code), não como substring de "encode".
    const std::string base = toLower(processName);
    if (base == "code" || base == "code helper" || base == "code helper (plugin)") {
        return true;
    }
    return false;
}

} // namespace

void resolveBundleMetadata(AppIdentity& id) {
    const std::string cacheKey = !id.executablePath.empty() ? id.executablePath : id.bundleId;
    if (cacheKey.empty() && id.bundleId.empty()) {
        return;
    }
    {
        std::lock_guard<std::mutex> lock(g_mu);
        const auto it = g_cache.find(cacheKey);
        if (it != g_cache.end()) {
            if (id.bundleId.empty()) {
                id.bundleId = it->second.bundleId;
            }
            if (id.category.empty()) {
                id.category = it->second.category;
            }
            return;
        }
    }

    @autoreleasepool {
        const std::string appPath = appBundlePath(id.executablePath);
        NSBundle* bundle = nil;
        if (!appPath.empty()) {
            bundle = [NSBundle bundleWithPath:[NSString stringWithUTF8String:appPath.c_str()]];
        }
        if (bundle) {
            if (id.bundleId.empty()) {
                id.bundleId = nsToStd(bundle.bundleIdentifier);
            }
            NSString* cat = bundle.infoDictionary[@"LSApplicationCategoryType"];
            if ([cat isKindOfClass:[NSString class]]) {
                id.category = nsToStd(cat);
            }
        }
    }

    std::lock_guard<std::mutex> lock(g_mu);
    g_cache[cacheKey] = CachedMeta{id.bundleId, id.category};
}

bool isGameCategory(const std::string& category) {
    const std::string c = toLower(category);
    if (c.empty()) {
        return false;
    }
    if (c == "public.app-category.games") {
        return true;
    }
    // public.app-category.board-games, action-games, ...
    const std::string tail = "-games";
    return c.size() > tail.size() && c.compare(c.size() - tail.size(), tail.size(), tail) == 0;
}

bool isNonGameCategory(const std::string& category) {
    const std::string c = toLower(category);
    if (c.empty()) {
        return false;
    }
    static const char* k[] = {
        "public.app-category.developer-tools",
        "public.app-category.utilities",
        "public.app-category.productivity",
        "public.app-category.business",
        "public.app-category.social-networking",
        "public.app-category.finance",
        "public.app-category.news",
        "public.app-category.reference",
        "public.app-category.weather",
        "public.app-category.medical",
        "public.app-category.healthcare-fitness",
        "public.app-category.lifestyle",
        "public.app-category.graphics-design",
        "public.app-category.photography",
        "public.app-category.video",
        "public.app-category.music",
        "public.app-category.education",
        "public.app-category.developer",
        nullptr,
    };
    for (int i = 0; k[i]; ++i) {
        if (c == k[i]) {
            return true;
        }
    }
    return false;
}

bool isGameInstallPath(const std::string& path) {
    const std::string p = toLower(path);
    if (p.empty()) {
        return false;
    }
    static const char* k[] = {
        "/steamapps/common/",
        "/steamapps/compatdata/",
        "/heroic/",
        "/lutris/",
        "/bottles/",
        "/gog games/",
        "/gog galaxy/",
        "/wineprefixes/",
        "\\steamapps\\common\\",
        nullptr,
    };
    for (int i = 0; k[i]; ++i) {
        if (p.find(k[i]) != std::string::npos) {
            return true;
        }
    }
    return false;
}

bool isDeniedNonGame(const AppIdentity& raw) {
    AppIdentity id = raw;
    resolveBundleMetadata(id);
    if (bundleIsDenied(toLower(id.bundleId))) {
        return true;
    }
    if (id.bundleId.empty() && nameIsDenied(id.processName, id.executablePath)) {
        return true;
    }
    // Mesmo com bundle id, nomes inequívocos (Activity Monitor, idea, …) como rede de segurança.
    if (nameIsDenied(id.processName, /*path*/ {})) {
        return true;
    }
    return false;
}

GameAdmission admitAsGame(
    AppIdentity& id,
    const bool installedMatch,
    const bool fullscreen,
    const bool sustainedHighGpu
) {
    resolveBundleMetadata(id);
    if (isDeniedNonGame(id)) {
        return GameAdmission::Denied;
    }
    const bool mainBinary = isGameInstallPath(id.executablePath)
        || toLower(id.executablePath).find(".app/contents/macos/") != std::string::npos
        || id.executablePath.empty();
    // Helpers dentro do .app (ex.: motor sjeng do Chess) herdam a categoria do bundle,
    // mas não são o processo do jogo a acompanhar.
    if ((isGameCategory(id.category) && mainBinary) || installedMatch
        || isGameInstallPath(id.executablePath)) {
        return GameAdmission::AcceptedGame;
    }
    if (isNonGameCategory(id.category)) {
        return GameAdmission::Rejected;
    }
    if (fullscreen && sustainedHighGpu) {
        return GameAdmission::AcceptedStrongHeuristic;
    }
    return GameAdmission::Rejected;
}

} // namespace ny::infra::mac::app
