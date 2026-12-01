/**
 * @file FpsTargetSettings.cpp
 * @author Marcos Henrique
 * @date 30/11/2026
 */
#include "FpsTargetSettings.hpp"

#include <QRegularExpression>
#include <QSettings>

namespace ny::ui::services {

namespace {

QStringList toQt(const std::vector<std::string>& list)
{
    QStringList out;
    for (const auto& s : list) out << QString::fromStdString(s);
    return out;
}

std::vector<std::string> toStd(const QStringList& list)
{
    std::vector<std::string> out;
    for (const auto& s : list) out.push_back(s.toStdString());
    return out;
}

QStringList cleaned(const QStringList& list)
{
    QStringList out;
    for (const auto& s : list) {
        const QString t = s.trimmed();
        if (!t.isEmpty() && !out.contains(t, Qt::CaseInsensitive)) out << t;
    }
    return out;
}

} // namespace

FpsTargetSettings FpsTargetSettings::defaults()
{
    FpsTargetSettings s;
    s.allowlist = toQt(ny::infra::common::frame::defaultFpsAllowlist());
    s.denylist  = toQt(ny::infra::common::frame::defaultFpsDenylist());
    s.gpuThresholdPercent = 15;
    return s;
}

FpsTargetSettings FpsTargetSettings::load()
{
    FpsTargetSettings s = defaults();
    QSettings settings(QStringLiteral("Nyfari"), QStringLiteral("NyFusionMonitor"));
    settings.beginGroup(QStringLiteral("fps"));
    if (settings.contains(QStringLiteral("allowlist"))) {
        s.allowlist = cleaned(settings.value(QStringLiteral("allowlist")).toStringList());
    }
    if (settings.contains(QStringLiteral("denylist"))) {
        s.denylist = cleaned(settings.value(QStringLiteral("denylist")).toStringList());
    }
    s.gpuThresholdPercent = qBound(1, settings.value(QStringLiteral("gpuThresholdPercent"), 15).toInt(), 100);
    settings.endGroup();
    return s;
}

void FpsTargetSettings::save() const
{
    QSettings settings(QStringLiteral("Nyfari"), QStringLiteral("NyFusionMonitor"));
    settings.beginGroup(QStringLiteral("fps"));
    settings.setValue(QStringLiteral("allowlist"), cleaned(allowlist));
    settings.setValue(QStringLiteral("denylist"), cleaned(denylist));
    settings.setValue(QStringLiteral("gpuThresholdPercent"), qBound(1, gpuThresholdPercent, 100));
    settings.endGroup();
}

ny::infra::common::frame::FrameTargetPolicy FpsTargetSettings::toPolicy() const
{
    ny::infra::common::frame::FrameTargetPolicy p;
    p.allowlist = toStd(cleaned(allowlist));
    p.denylist  = toStd(cleaned(denylist));
    p.gpuThresholdPercent = qBound(1, gpuThresholdPercent, 100);
    p.gpuDropPercent = ny::infra::common::frame::FrameTargetPolicy::dropPercentFor(p.gpuThresholdPercent);
    return p;
}

QStringList FpsTargetSettings::parseList(const QString& text)
{
    static const QRegularExpression sep(QStringLiteral("[,;\\r\\n]+"));
    return cleaned(text.split(sep, Qt::SkipEmptyParts));
}

} // namespace ny::ui::services
