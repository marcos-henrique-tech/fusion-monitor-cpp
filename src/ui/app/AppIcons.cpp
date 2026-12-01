/**
 * @file AppIcons.cpp
 * @author Marcos Henrique
 * @date 29/11/2026
 */
#include "AppIcons.hpp"
#include "ThemeAppearance.hpp"

#include <QGuiApplication>
#include <QSettings>
#include <QStyleHints>

namespace ny::ui::app {

ShellTheme AppIcons::systemShellTheme() {
#if defined(Q_OS_WIN)
    // 0 = barra de tarefas/bandeja escura (padrão do Windows 10/11), 1 = clara.
    const QSettings personalize(
        QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize"),
        QSettings::NativeFormat);
    return personalize.value(QStringLiteral("SystemUsesLightTheme"), 0).toInt() == 1
        ? ShellTheme::Light
        : ShellTheme::Dark;
#else
    return isLightAppearance() ? ShellTheme::Light : ShellTheme::Dark;
#endif
}

QIcon AppIcons::appIcon(const ShellTheme theme) {
    QIcon icon;
    for (const int size : {16, 20, 24}) {
        icon.addFile(QStringLiteral(":/icons/fm-glyph-%1.png").arg(size), QSize(size, size));
    }
    const QString variant = theme == ShellTheme::Light ? QStringLiteral("light") : QStringLiteral("dark");
    for (const int size : {32, 40, 48, 64, 128, 256}) {
        icon.addFile(QStringLiteral(":/icons/fm-tile-%1-%2.png").arg(variant).arg(size), QSize(size, size));
    }
    return icon;
}

QIcon AppIcons::menuBarIcon(const ShellTheme theme) {
#if defined(Q_OS_MACOS)
    Q_UNUSED(theme);
    QIcon icon;
    for (const int size : {16, 20, 24, 32, 64}) {
        icon.addFile(QStringLiteral(":/icons/fm-menubar-%1.png").arg(size), QSize(size, size));
    }
    icon.setIsMask(true);
    return icon;
#else
    return appIcon(theme);
#endif
}

ShellThemeWatcher::ShellThemeWatcher(QObject* parent)
    : QObject(parent)
    , m_theme(AppIcons::systemShellTheme())
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged,
            this, &ShellThemeWatcher::reevaluate);
#endif
#if defined(Q_OS_WIN)
    // O Qt só sinaliza o tema dos apps; o da barra de tarefas (SystemUsesLightTheme)
    // pode mudar sozinho. Uma leitura de registro a cada 5 s é barata.
    m_pollTimer.setInterval(5000);
    connect(&m_pollTimer, &QTimer::timeout, this, &ShellThemeWatcher::reevaluate);
    m_pollTimer.start();
#endif
}

void ShellThemeWatcher::reevaluate() {
    const ShellTheme theme = AppIcons::systemShellTheme();
    if (theme != m_theme) {
        m_theme = theme;
        emit themeChanged(theme);
    }
#if defined(Q_OS_MACOS)
    // Mesmo se o ícone (dark/light tiles) não mudar, o QSS Sistema deve acompanhar o macOS.
    if (appearanceMode() == AppearanceMode::System) {
        applyAppearanceStyleSheet();
    }
#endif
}

} // namespace ny::ui::app
