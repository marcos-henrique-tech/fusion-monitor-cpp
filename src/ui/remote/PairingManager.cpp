/**
 * @file PairingManager.cpp
 * @author Marcos Henrique
 * @date 30/11/2026
 */
#include "PairingManager.hpp"

#include <QCryptographicHash>
#include <QDebug>
#include <QRandomGenerator>
#include <QSettings>
#include <QUuid>

namespace ny::ui::remote {

namespace {

QString randomBase64Url(const int bytes) {
    QByteArray raw(bytes, Qt::Uninitialized);
    for (int i = 0; i < bytes; ++i) {
        raw[i] = static_cast<char>(QRandomGenerator::system()->bounded(256));
    }
    return QString::fromLatin1(raw.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
}

QByteArray sha256Hex(const QString& value) {
    return QCryptographicHash::hash(value.toUtf8(), QCryptographicHash::Sha256).toHex();
}

/// Comparação em tempo constante (não vaza por tempo quantos caracteres conferem).
bool constantTimeEquals(const QByteArray& a, const QByteArray& b) {
    if (a.size() != b.size()) {
        return false;
    }
    unsigned char diff = 0;
    for (qsizetype i = 0; i < a.size(); ++i) {
        diff |= static_cast<unsigned char>(a[i] ^ b[i]);
    }
    return diff == 0;
}

} // namespace

PairingManager::PairingManager(QObject* parent)
    : QObject(parent)
{
    auto settings = openSettings();
    m_serverId = settings->value(QStringLiteral("mobile/serverId")).toString();
    if (m_serverId.isEmpty()) {
        m_serverId = QUuid::createUuid().toString(QUuid::WithoutBraces);
        settings->setValue(QStringLiteral("mobile/serverId"), m_serverId);
    }
    m_expiryTimer.setSingleShot(true);
    connect(&m_expiryTimer, &QTimer::timeout, this, &PairingManager::closeWindow);
}

PairingManager::~PairingManager() = default;

std::unique_ptr<QSettings> PairingManager::openSettings() {
    const QString ini = qEnvironmentVariable("NY_MOBILE_SETTINGS_INI");
    if (!ini.isEmpty()) {
        return std::make_unique<QSettings>(ini, QSettings::IniFormat);
    }
    return std::make_unique<QSettings>(QStringLiteral("Nyfari"), QStringLiteral("NyFusionMonitor"));
}

void PairingManager::openWindow(const int seconds) {
    m_pin = QStringLiteral("%1").arg(QRandomGenerator::system()->bounded(1000000), 6, 10, QLatin1Char('0'));
    m_code = randomBase64Url(16);
    m_failedAttempts = 0;
    m_windowOpen = true;
    m_expiresAt = QDateTime::currentDateTimeUtc().addSecs(seconds);
    m_expiryTimer.start(seconds * 1000);
    qInfo().noquote() << "[Mobile] pareamento aberto por" << seconds << "s";
    emit windowChanged();
}

void PairingManager::closeWindow() {
    if (!m_windowOpen) {
        return;
    }
    m_windowOpen = false;
    m_pin.clear();
    m_code.clear();
    m_expiryTimer.stop();
    qInfo().noquote() << "[Mobile] pareamento fechado";
    emit windowChanged();
}

PairingManager::Result PairingManager::verifySecret(const QString& candidate, const QString& expected) {
    if (!m_windowOpen) {
        return Result::WindowClosed;
    }
    if (constantTimeEquals(sha256Hex(candidate), sha256Hex(expected))) {
        return Result::Ok;
    }
    ++m_failedAttempts;
    if (m_failedAttempts >= kMaxFailedAttempts) {
        qInfo().noquote() << "[Mobile] tentativas de pareamento esgotadas; abra o pareamento de novo";
        closeWindow();
        return Result::LockedOut;
    }
    return Result::Invalid;
}

PairingManager::Result PairingManager::verifyPin(const QString& pin) {
    return verifySecret(pin.trimmed(), m_pin);
}

PairingManager::Result PairingManager::verifyCode(const QString& code) {
    return verifySecret(code.trimmed(), m_code);
}

PairingManager::Issued PairingManager::registerDevice(const QString& deviceName) {
    Issued issued;
    issued.deviceId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    issued.token = randomBase64Url(32);
    const QString name = deviceName.trimmed().left(64).isEmpty() ? QStringLiteral("Dispositivo") : deviceName.trimmed().left(64);
    const QString now = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);

    auto settings = openSettings();
    settings->beginGroup(QStringLiteral("mobile/devices/") + issued.deviceId);
    settings->setValue(QStringLiteral("name"), name);
    settings->setValue(QStringLiteral("tokenSha256"), QString::fromLatin1(sha256Hex(issued.token)));
    settings->setValue(QStringLiteral("pairedAt"), now);
    settings->setValue(QStringLiteral("lastSeen"), now);
    settings->endGroup();
    settings->sync();

    qInfo().noquote() << "[Mobile] dispositivo pareado:" << name << issued.deviceId;
    closeWindow();   // código de uso único
    emit devicePaired(issued.deviceId, name);
    emit devicesChanged();
    return issued;
}

std::optional<QString> PairingManager::verifyToken(const QString& deviceId, const QString& token) {
    if (deviceId.isEmpty() || token.isEmpty() || deviceId.contains(QLatin1Char('/'))) {
        return std::nullopt;
    }
    auto settings = openSettings();
    settings->beginGroup(QStringLiteral("mobile/devices/") + deviceId);
    const QByteArray stored = settings->value(QStringLiteral("tokenSha256")).toString().toLatin1();
    const QString name = settings->value(QStringLiteral("name")).toString();
    const QDateTime lastSeen = QDateTime::fromString(settings->value(QStringLiteral("lastSeen")).toString(), Qt::ISODate);
    settings->endGroup();
    if (stored.isEmpty() || !constantTimeEquals(sha256Hex(token), stored)) {
        return std::nullopt;
    }
    if (lastSeen.isValid() && lastSeen.daysTo(QDateTime::currentDateTimeUtc()) > kTokenIdleExpiryDays) {
        qInfo().noquote() << "[Mobile] token expirado por inatividade:" << name;
        revoke(deviceId);
        return std::nullopt;
    }
    settings->setValue(QStringLiteral("mobile/devices/") + deviceId + QStringLiteral("/lastSeen"),
                       QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
    return name;
}

QList<PairingManager::Device> PairingManager::devices() const {
    QList<Device> list;
    auto settings = openSettings();
    settings->beginGroup(QStringLiteral("mobile/devices"));
    for (const QString& id : settings->childGroups()) {
        Device d;
        d.id = id;
        d.name = settings->value(id + QStringLiteral("/name")).toString();
        d.pairedAt = QDateTime::fromString(settings->value(id + QStringLiteral("/pairedAt")).toString(), Qt::ISODate);
        d.lastSeen = QDateTime::fromString(settings->value(id + QStringLiteral("/lastSeen")).toString(), Qt::ISODate);
        list.push_back(d);
    }
    settings->endGroup();
    return list;
}

bool PairingManager::revoke(const QString& deviceId) {
    if (deviceId.isEmpty() || deviceId.contains(QLatin1Char('/'))) {
        return false;
    }
    auto settings = openSettings();
    const QString group = QStringLiteral("mobile/devices/") + deviceId;
    if (!settings->contains(group + QStringLiteral("/tokenSha256"))) {
        return false;
    }
    settings->remove(group);
    settings->sync();
    qInfo().noquote() << "[Mobile] dispositivo removido:" << deviceId;
    emit deviceRevoked(deviceId);
    emit devicesChanged();
    return true;
}

void PairingManager::revokeAll() {
    for (const Device& d : devices()) {
        revoke(d.id);
    }
}

} // namespace ny::ui::remote