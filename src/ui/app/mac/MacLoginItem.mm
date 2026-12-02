// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
#import "MacLoginItem.hpp"

#import <Foundation/Foundation.h>
#import <ServiceManagement/ServiceManagement.h>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QTextStream>

#include <unistd.h>

namespace ny::ui::app::mac {
namespace {

constexpr auto kLabel = "com.nyfari.NyFusionMonitor";

QString launchAgentPath() {
    const QString home = QStandardPaths::writableLocation(QStandardPaths::HomeLocation);
    return home + QStringLiteral("/Library/LaunchAgents/com.nyfari.NyFusionMonitor.plist");
}

QString executablePath() {
    return QCoreApplication::applicationFilePath();
}

QString agentPlistContents(const QString& exe) {
    QString xml;
    QTextStream s(&xml);
    s << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
         "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" "
         "\"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
         "<plist version=\"1.0\">\n<dict>\n"
         "    <key>Label</key>\n    <string>" << kLabel << "</string>\n"
         "    <key>ProgramArguments</key>\n    <array>\n"
         "        <string>" << exe.toHtmlEscaped() << "</string>\n"
         "        <string>--background</string>\n"
         "    </array>\n"
         "    <key>RunAtLoad</key>\n    <true/>\n"
         "    <key>KeepAlive</key>\n    <false/>\n"
         "    <key>ProcessType</key>\n    <string>Interactive</string>\n"
         "</dict>\n</plist>\n";
    return xml;
}

bool bootstrapLaunchAgent(QString* errorOut) {
    const QString path = launchAgentPath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        if (errorOut) {
            *errorOut = QStringLiteral("não foi possível escrever %1").arg(path);
        }
        return false;
    }
    f.write(agentPlistContents(executablePath()).toUtf8());
    f.close();

    const QString uid = QString::number(getuid());
    const int rc = QProcess::execute(QStringLiteral("/bin/launchctl"),
                                     {QStringLiteral("bootstrap"),
                                      QStringLiteral("gui/%1").arg(uid), path});
    if (rc != 0) {
        // Já carregado: tenta bootout + bootstrap.
        QProcess::execute(QStringLiteral("/bin/launchctl"),
                          {QStringLiteral("bootout"), QStringLiteral("gui/%1").arg(uid), path});
        const int rc2 = QProcess::execute(QStringLiteral("/bin/launchctl"),
                                          {QStringLiteral("bootstrap"),
                                           QStringLiteral("gui/%1").arg(uid), path});
        if (rc2 != 0) {
            if (errorOut) {
                *errorOut = QStringLiteral("launchctl bootstrap falhou (código %1)").arg(rc2);
            }
            return false;
        }
    }
    return true;
}

bool bootoutLaunchAgent() {
    const QString path = launchAgentPath();
    const QString uid = QString::number(getuid());
    if (QFile::exists(path)) {
        QProcess::execute(QStringLiteral("/bin/launchctl"),
                          {QStringLiteral("bootout"), QStringLiteral("gui/%1").arg(uid), path});
        QFile::remove(path);
    }
    return true;
}

bool launchAgentEnabled() {
    return QFile::exists(launchAgentPath());
}

#if defined(__MAC_OS_X_VERSION_MAX_ALLOWED) && __MAC_OS_X_VERSION_MAX_ALLOWED >= 130000
bool smAvailable() {
    if (@available(macOS 13.0, *)) {
        return true;
    }
    return false;
}

SMAppService* mainService() API_AVAILABLE(macos(13.0)) {
    return [SMAppService mainAppService];
}
#endif

} // namespace

LoginItemStatus MacLoginItem::status() {
#if defined(__MAC_OS_X_VERSION_MAX_ALLOWED) && __MAC_OS_X_VERSION_MAX_ALLOWED >= 130000
    if (smAvailable()) {
        if (@available(macOS 13.0, *)) {
            switch (mainService().status) {
            case SMAppServiceStatusEnabled:
                return LoginItemStatus::Enabled;
            case SMAppServiceStatusRequiresApproval:
                return LoginItemStatus::RequiresApproval;
            case SMAppServiceStatusNotRegistered:
            case SMAppServiceStatusNotFound:
                return launchAgentEnabled() ? LoginItemStatus::Enabled : LoginItemStatus::Disabled;
            default:
                return launchAgentEnabled() ? LoginItemStatus::Enabled : LoginItemStatus::Disabled;
            }
        }
    }
#endif
    return launchAgentEnabled() ? LoginItemStatus::Enabled : LoginItemStatus::Disabled;
}

bool MacLoginItem::isEnabled() {
    const auto s = status();
    return s == LoginItemStatus::Enabled || s == LoginItemStatus::RequiresApproval;
}

bool MacLoginItem::setEnabled(const bool enabled, QString* errorOut) {
    if (errorOut) {
        errorOut->clear();
    }
#if defined(__MAC_OS_X_VERSION_MAX_ALLOWED) && __MAC_OS_X_VERSION_MAX_ALLOWED >= 130000
    if (smAvailable()) {
        if (@available(macOS 13.0, *)) {
            NSError* err = nil;
            BOOL ok = NO;
            if (enabled) {
                ok = [mainService() registerAndReturnError:&err];
                // Já registado conta como sucesso.
                if (!ok && err) {
                    // Já registado (ou equivalente) conta como sucesso.
                    const NSInteger code = err.code;
                    if (code == 2 /* already registered, histórico */) {
                        ok = YES;
                        err = nil;
                    }
                }
            } else {
                ok = [mainService() unregisterAndReturnError:&err];
                if (!ok) {
                    // Não estava registado — ainda limpamos o LaunchAgent legado.
                    ok = YES;
                    err = nil;
                }
                bootoutLaunchAgent();
            }
            if (!ok) {
                // Binário fora de um .app (ex.: cmake-build): cai no LaunchAgent.
                const QString smErr = err
                    ? QString::fromUtf8(err.localizedDescription.UTF8String)
                    : QStringLiteral("SMAppService falhou");
                if (enabled) {
                    if (bootstrapLaunchAgent(errorOut)) {
                        return true;
                    }
                    if (errorOut && errorOut->isEmpty()) {
                        *errorOut = smErr;
                    } else if (errorOut) {
                        *errorOut = smErr + QStringLiteral(" / ") + *errorOut;
                    }
                    return false;
                }
                if (errorOut) {
                    *errorOut = smErr;
                }
                return false;
            }
            if (enabled && mainService().status == SMAppServiceStatusRequiresApproval) {
                if (errorOut) {
                    *errorOut = QStringLiteral(
                        "Autorize o NyFusion Monitor em Ajustes do Sistema > Geral > Itens de Login.");
                }
                return true;
            }
            return true;
        }
    }
#endif
    if (enabled) {
        return bootstrapLaunchAgent(errorOut);
    }
    bootoutLaunchAgent();
    return true;
}

QString MacLoginItem::statusText() {
    switch (status()) {
    case LoginItemStatus::Enabled:
        return QStringLiteral("ativado no login");
    case LoginItemStatus::RequiresApproval:
        return QStringLiteral("aguardando autorização em Ajustes > Geral > Itens de Login");
    case LoginItemStatus::Disabled:
        return QStringLiteral("desativado");
    case LoginItemStatus::Error:
        return QStringLiteral("erro");
    }
    return {};
}

} // namespace ny::ui::app::mac
