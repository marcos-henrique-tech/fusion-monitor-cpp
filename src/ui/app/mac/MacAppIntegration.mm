// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
#import "MacAppIntegration.hpp"

#import <AppKit/AppKit.h>
#import <Network/Network.h>
#import <objc/runtime.h>

#include <QTimer>

#include <QtCore/QDebug>

namespace ny::ui::app::mac {
namespace {

MacAppIntegration* g_instance = nullptr;
using ReopenIMP = BOOL (*)(id, SEL, NSApplication*, BOOL);
using SetDelegateIMP = void (*)(id, SEL, id);
ReopenIMP g_originalReopen = nullptr;
SetDelegateIMP g_originalSetDelegate = nullptr;
bool g_reopenHooked = false;

BOOL ny_applicationShouldHandleReopen(id self, SEL sel, NSApplication* app, BOOL hasVisibleWindows) {
    if (g_instance) {
        emit g_instance->dockReopenRequested();
    }
    if (g_originalReopen) {
        return g_originalReopen(self, sel, app, hasVisibleWindows);
    }
    (void)app;
    (void)hasVisibleWindows;
    (void)self;
    (void)sel;
    return YES;
}

void hookReopenOnDelegate(id delegate) {
    if (!delegate) {
        return;
    }
    Class cls = [delegate class];
    const SEL sel = @selector(applicationShouldHandleReopen:hasVisibleWindows:);
    const Method method = class_getInstanceMethod(cls, sel);
    if (method) {
        const IMP current = method_getImplementation(method);
        if (current == reinterpret_cast<IMP>(ny_applicationShouldHandleReopen)) {
            g_reopenHooked = true;
            return;
        }
        g_originalReopen = reinterpret_cast<ReopenIMP>(
            method_setImplementation(method, reinterpret_cast<IMP>(ny_applicationShouldHandleReopen)));
        g_reopenHooked = true;
        qInfo().noquote() << "[App] hook de reabertura do Dock instalado em" << QString::fromUtf8(class_getName(cls));
    } else if (class_addMethod(cls, sel, reinterpret_cast<IMP>(ny_applicationShouldHandleReopen), "c@:@c")) {
        g_reopenHooked = true;
        qInfo().noquote() << "[App] hook de reabertura do Dock adicionado em" << QString::fromUtf8(class_getName(cls));
    }
}

void ny_applicationSetDelegate(id self, SEL sel, id delegate) {
    if (g_originalSetDelegate) {
        g_originalSetDelegate(self, sel, delegate);
    }
    hookReopenOnDelegate(delegate);
}

void hookSetDelegate() {
    if (g_originalSetDelegate) {
        return;
    }
    Class cls = [NSApplication class];
    const SEL sel = @selector(setDelegate:);
    const Method method = class_getInstanceMethod(cls, sel);
    if (!method) {
        return;
    }
    g_originalSetDelegate = reinterpret_cast<SetDelegateIMP>(
        method_setImplementation(method, reinterpret_cast<IMP>(ny_applicationSetDelegate)));
}

void hookReopenSelector() {
    hookSetDelegate();
    hookReopenOnDelegate([NSApp delegate]);
}

} // namespace

MacAppIntegration::MacAppIntegration(QObject* parent)
    : QObject(parent)
{
}

MacAppIntegration::~MacAppIntegration() {
    if (g_instance == this) {
        g_instance = nullptr;
    }
    if (m_pathMonitor) {
        nw_path_monitor_cancel((__bridge nw_path_monitor_t)m_pathMonitor);
        CFBridgingRelease(m_pathMonitor);
        m_pathMonitor = nullptr;
    }
    if (m_observers) {
        NSArray* tokens = CFBridgingRelease(m_observers);
        m_observers = nullptr;
        for (id token in tokens) {
            [[NSNotificationCenter defaultCenter] removeObserver:token];
            [[[NSWorkspace sharedWorkspace] notificationCenter] removeObserver:token];
        }
    }
}

void MacAppIntegration::install() {
    if (g_instance && g_instance != this) {
        return;
    }
    g_instance = this;

    hookReopenSelector();
    // O delegate do Qt às vezes só existe depois do primeiro evento.
    QTimer::singleShot(0, this, []() { hookReopenSelector(); });
    QTimer::singleShot(200, this, []() { hookReopenSelector(); });
    QTimer::singleShot(1000, this, []() {
        hookReopenSelector();
        if (!g_reopenHooked) {
            qWarning().noquote() << "[App] não foi possível instalar o hook de reabertura do Dock";
        }
    });

    NSMutableArray* tokens = [NSMutableArray array];
    NSNotificationCenter* ws = [[NSWorkspace sharedWorkspace] notificationCenter];
    NSNotificationCenter* app = [NSNotificationCenter defaultCenter];

    auto addWs = [&](NSNotificationName name, void (^block)(NSNotification*)) {
        id t = [ws addObserverForName:name object:nil queue:[NSOperationQueue mainQueue] usingBlock:block];
        if (t) {
            [tokens addObject:t];
        }
    };
    auto addApp = [&](NSNotificationName name, void (^block)(NSNotification*)) {
        id t = [app addObserverForName:name object:nil queue:[NSOperationQueue mainQueue] usingBlock:block];
        if (t) {
            [tokens addObject:t];
        }
    };

    addApp(NSApplicationDidBecomeActiveNotification, ^(NSNotification*) {
        if (g_instance) {
            emit g_instance->applicationBecameActive();
        }
    });
    addWs(NSWorkspaceDidWakeNotification, ^(NSNotification*) {
        if (g_instance) {
            emit g_instance->systemDidWake();
        }
    });
    addWs(NSWorkspaceSessionDidBecomeActiveNotification, ^(NSNotification*) {
        if (g_instance) {
            emit g_instance->systemDidWake();
        }
    });

    m_observers = const_cast<void*>(CFBridgingRetain(tokens));

    nw_path_monitor_t monitor = nw_path_monitor_create();
    nw_path_monitor_set_queue(monitor, dispatch_get_main_queue());
    __block bool first = true;
    nw_path_monitor_set_update_handler(monitor, ^(nw_path_t path) {
        (void)path;
        if (first) {
            first = false;
            return; // ignora o callback inicial
        }
        if (g_instance) {
            emit g_instance->networkPathChanged();
        }
    });
    nw_path_monitor_start(monitor);
    m_pathMonitor = const_cast<void*>(CFBridgingRetain(monitor));
}

} // namespace ny::ui::app::mac
