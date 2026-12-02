// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
#import "MacProcessProbe.hpp"

#import <AppKit/AppKit.h>
#import <CoreGraphics/CoreGraphics.h>

#include <libproc.h>
#include <sys/sysctl.h>

#include <algorithm>
#include <vector>

namespace ny::ui::services::mac {
namespace {

QString nsToQ(NSString* s) {
    if (!s) {
        return {};
    }
    return QString::fromUtf8([s UTF8String] ?: "");
}

bool windowLooksFullscreen(CGRect r, NSScreen* screen) {
    if (!screen || r.size.width < 2.0 || r.size.height < 2.0) {
        return false;
    }
    // SC/CG usam origem no canto superior esquerdo; NSScreen.frame, no inferior.
    CGFloat maxY = 0;
    for (NSScreen* s in [NSScreen screens]) {
        maxY = std::max(maxY, NSMaxY(s.frame));
    }
    const NSRect cocoa = NSMakeRect(r.origin.x, maxY - r.origin.y - r.size.height,
                                    r.size.width, r.size.height);
    const NSRect sv = screen.frame;
    const NSRect inter = NSIntersectionRect(sv, cocoa);
    const CGFloat area = inter.size.width * inter.size.height;
    const CGFloat screenArea = sv.size.width * sv.size.height;
    return screenArea > 0 && area >= screenArea * 0.85
        && cocoa.size.width >= sv.size.width * 0.95
        && cocoa.size.height >= sv.size.height * 0.90;
}

NSScreen* screenContaining(CGRect r) {
    CGFloat maxY = 0;
    for (NSScreen* s in [NSScreen screens]) {
        maxY = std::max(maxY, NSMaxY(s.frame));
    }
    const NSRect cocoa = NSMakeRect(r.origin.x, maxY - r.origin.y - r.size.height,
                                    r.size.width, r.size.height);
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

} // namespace

std::optional<MacFrontmostApp> frontmostApplication() {
    @autoreleasepool {
        NSRunningApplication* front = [[NSWorkspace sharedWorkspace] frontmostApplication];
        if (!front || front.processIdentifier <= 0) {
            return std::nullopt;
        }
        MacFrontmostApp info;
        info.processId = static_cast<qint64>(front.processIdentifier);
        info.name = nsToQ(front.localizedName);
        if (front.executableURL) {
            info.executablePath = nsToQ(front.executableURL.path);
        }
        info.bundleId = nsToQ(front.bundleIdentifier);

        CFArrayRef list = CGWindowListCopyWindowInfo(kCGWindowListOptionOnScreenOnly, kCGNullWindowID);
        if (list) {
            const CFIndex n = CFArrayGetCount(list);
            for (CFIndex i = 0; i < n; ++i) {
                CFDictionaryRef d = static_cast<CFDictionaryRef>(CFArrayGetValueAtIndex(list, i));
                CFNumberRef owner = static_cast<CFNumberRef>(CFDictionaryGetValue(d, kCGWindowOwnerPID));
                int pid = 0;
                if (owner) {
                    CFNumberGetValue(owner, kCFNumberIntType, &pid);
                }
                if (pid != static_cast<int>(info.processId)) {
                    continue;
                }
                CFDictionaryRef b = static_cast<CFDictionaryRef>(CFDictionaryGetValue(d, kCGWindowBounds));
                if (!b) {
                    continue;
                }
                CGRect r{};
                if (!CGRectMakeWithDictionaryRepresentation(b, &r)) {
                    continue;
                }
                if (windowLooksFullscreen(r, screenContaining(r))) {
                    info.fullscreen = true;
                    break;
                }
            }
            CFRelease(list);
        }
        return info;
    }
}

QVector<MacProcessInfo> listProcesses(const qint64 excludePid) {
    QVector<MacProcessInfo> out;
    // proc_listpids(..., nullptr, 0) devolve o tamanho em bytes.
    int bytes = proc_listpids(PROC_ALL_PIDS, 0, nullptr, 0);
    if (bytes <= 0) {
        return out;
    }
    bytes += static_cast<int>(32 * sizeof(pid_t));
    std::vector<pid_t> pids(static_cast<std::size_t>(bytes) / sizeof(pid_t) + 8, 0);
    const int got = proc_listpids(PROC_ALL_PIDS, 0, pids.data(),
                                  static_cast<int>(pids.size() * sizeof(pid_t)));
    if (got <= 0) {
        return out;
    }
    const int count = got / static_cast<int>(sizeof(pid_t));
    out.reserve(count);
    char pathBuf[PROC_PIDPATHINFO_MAXSIZE];
    for (int i = 0; i < count; ++i) {
        const pid_t pid = pids[static_cast<std::size_t>(i)];
        if (pid <= 0 || static_cast<qint64>(pid) == excludePid) {
            continue;
        }
        MacProcessInfo info;
        info.processId = static_cast<qint64>(pid);
        pathBuf[0] = '\0';
        if (proc_pidpath(pid, pathBuf, sizeof(pathBuf)) > 0) {
            info.executablePath = QString::fromUtf8(pathBuf);
            const int slash = info.executablePath.lastIndexOf(QLatin1Char('/'));
            info.processName = slash >= 0 ? info.executablePath.mid(slash + 1) : info.executablePath;
        } else {
            struct proc_bsdshortinfo bsd {};
            if (proc_pidinfo(pid, PROC_PIDT_SHORTBSDINFO, 0, &bsd, sizeof(bsd)) == sizeof(bsd)) {
                info.processName = QString::fromUtf8(bsd.pbsi_comm);
            } else {
                continue;
            }
        }
        struct proc_taskinfo ti {};
        if (proc_pidinfo(pid, PROC_PIDTASKINFO, 0, &ti, sizeof(ti)) == sizeof(ti)) {
            info.rssKb = static_cast<qint64>(ti.pti_resident_size / 1024);
        }
        out.push_back(std::move(info));
    }
    return out;
}


QVector<MacProcessInfo> listGuiApplications(const qint64 excludePid) {
    QVector<MacProcessInfo> out;
    @autoreleasepool {
        NSArray<NSRunningApplication*>* apps = [[NSWorkspace sharedWorkspace] runningApplications];
        out.reserve(static_cast<int>(apps.count));
        char pathBuf[PROC_PIDPATHINFO_MAXSIZE];
        for (NSRunningApplication* app in apps) {
            const pid_t pid = app.processIdentifier;
            if (pid <= 0 || static_cast<qint64>(pid) == excludePid) {
                continue;
            }
            if (app.activationPolicy == NSApplicationActivationPolicyProhibited) {
                continue;
            }
            MacProcessInfo info;
            info.processId = static_cast<qint64>(pid);
            info.bundleId = nsToQ(app.bundleIdentifier);
            info.processName = nsToQ(app.localizedName);
            if (app.executableURL) {
                info.executablePath = nsToQ(app.executableURL.path);
                if (info.processName.isEmpty()) {
                    const int slash = info.executablePath.lastIndexOf(QLatin1Char('/'));
                    info.processName = slash >= 0 ? info.executablePath.mid(slash + 1) : info.executablePath;
                }
            } else {
                pathBuf[0] = '\0';
                if (proc_pidpath(pid, pathBuf, sizeof(pathBuf)) > 0) {
                    info.executablePath = QString::fromUtf8(pathBuf);
                }
            }
            struct proc_taskinfo ti {};
            if (proc_pidinfo(pid, PROC_PIDTASKINFO, 0, &ti, sizeof(ti)) == sizeof(ti)) {
                info.rssKb = static_cast<qint64>(ti.pti_resident_size / 1024);
            }
            out.push_back(std::move(info));
        }
    }
    return out;
}

} // namespace ny::ui::services::mac
