// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ThemeAppearance.hpp"

#include <QApplication>
#include <QDebug>
#include <QFile>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QSettings>
#include <QStyleHints>
#include <QWidget>

namespace ny::ui::app {
namespace {

constexpr auto kSettingsKey = "ui/appearance";

} // namespace

QString appearanceModeKey(const AppearanceMode mode) {
    switch (mode) {
    case AppearanceMode::Light:
        return QStringLiteral("light");
    case AppearanceMode::Dark:
        return QStringLiteral("dark");
    case AppearanceMode::System:
    default:
        return QStringLiteral("system");
    }
}

AppearanceMode appearanceModeFromKey(const QString& key) {
    if (key == QLatin1String("light")) {
        return AppearanceMode::Light;
    }
    if (key == QLatin1String("dark")) {
        return AppearanceMode::Dark;
    }
    return AppearanceMode::System;
}

AppearanceMode appearanceMode() {
#if defined(Q_OS_MACOS)
    const QSettings settings(QStringLiteral("Nyfari"), QStringLiteral("NyFusionMonitor"));
    return appearanceModeFromKey(settings.value(QLatin1String(kSettingsKey), QStringLiteral("system")).toString());
#else
    return AppearanceMode::Dark;
#endif
}

void setAppearanceMode(const AppearanceMode mode) {
    QSettings settings(QStringLiteral("Nyfari"), QStringLiteral("NyFusionMonitor"));
    settings.setValue(QLatin1String(kSettingsKey), appearanceModeKey(mode));
    applyAppearanceStyleSheet();
}

bool isLightAppearance() {
#if defined(Q_OS_MACOS)
    const auto mode = appearanceMode();
    if (mode == AppearanceMode::Light) {
        return true;
    }
    if (mode == AppearanceMode::Dark) {
        return false;
    }
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    return QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Light;
#else
    return false;
#endif
#else
    return false;
#endif
}

void registerBundledFonts() {
    const QStringList fonts = {
        QStringLiteral(":/fonts/Inter-Regular.ttf"),
        QStringLiteral(":/fonts/Inter-Medium.ttf"),
        QStringLiteral(":/fonts/Inter-SemiBold.ttf"),
        QStringLiteral(":/fonts/Inter-Bold.ttf"),
    };
    for (const QString& path : fonts) {
        const int id = QFontDatabase::addApplicationFont(path);
        if (id < 0) {
            qWarning().noquote() << "[App] não foi possível carregar a fonte" << path;
        }
    }
}

void applyAppearanceStyleSheet() {
    const QString path = isLightAppearance()
        ? QStringLiteral(":/styles/theme-light.qss")
        : QStringLiteral(":/styles/theme.qss");
    QFile file(path);
    if (file.open(QFile::ReadOnly | QFile::Text)) {
        QString sheet = QString::fromUtf8(file.readAll());
#if defined(Q_OS_MACOS)
        // Evita avisos de alias do Qt por fontes só do Windows/Linux.
        sheet.replace(QLatin1String("\"Segoe UI\", "), QString());
        sheet.replace(QLatin1String("\"Ubuntu\", "), QString());
#endif
        qApp->setStyleSheet(sheet);
    } else {
        qWarning().noquote() << "[App] não foi possível carregar o tema" << path;
    }
    if (qApp) {
        for (QWidget* w : qApp->allWidgets()) {
            w->update();
        }
    }
}

ThemePaint themePaint() {
    if (isLightAppearance()) {
        return ThemePaint{
            QColor(0xE8, 0xEE, 0xF4),
            QColor(0xC5, 0xD2, 0xDE),
            QColor(0xB0, 0xC0, 0xCE),
            QColor(0x5A, 0x6C, 0x7C),
            QColor(0x3A, 0x4A, 0x5A),
            QColor(0xA8, 0xB8, 0xC6),
        };
    }
    return ThemePaint{
        QColor(0x0A, 0x14, 0x20),
        QColor(0x0D, 0x1C, 0x2C),
        QColor(0x14, 0x24, 0x38),
        QColor(0x34, 0x52, 0x6A),
        QColor(0x48, 0x68, 0x84),
        QColor(0x12, 0x22, 0x32),
    };
}

} // namespace ny::ui::app
