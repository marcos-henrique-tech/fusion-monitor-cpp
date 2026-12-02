/**
 * @file MobileServer.cpp
 * @author Marcos Henrique
 * @date 30/11/2026
 */
#include "MobileServer.hpp"

#include <atomic>
#include <mutex>

#include <QCoreApplication>
#include <QDateTime>
#include <QDebug>
#include <QHostInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkInterface>
#include <QSettings>

#if defined(Q_OS_MACOS)
#include "mac/sensors/cpu/MacCpuFrequencySensor.hpp"
#endif
#include <QTimer>

#include "app/MonitorRuntime.hpp"
#include "app/SampleInterval.hpp"
#include "metrics/IMetricsPublisher.hpp"
#include "remote/PairingManager.hpp"
#include "remote/ServiceAdvertiser.hpp"
#include "remote/WebSocketServer.hpp"
#include "serialization/MetricsSnapshotJson.hpp"
#include "services/MetricsHub.hpp"

namespace ny::ui::remote {

#if defined(Q_OS_MACOS)
namespace {
    int g_macMobileLive = 0;
    void syncMacFrequencyConsumer(int authenticated) {
        const int want = authenticated > 0 ? 1 : 0;
        if (want == g_macMobileLive) {
            return;
        }
        if (want) {
            ny::infra::mac::sensor::MacCpuFrequencySensor::addLiveConsumer();
        } else {
            ny::infra::mac::sensor::MacCpuFrequencySensor::removeLiveConsumer();
        }
        g_macMobileLive = want;
    }
}
#endif


// ── Adaptador IMetricsPublisher (chamado na thread de coleta do MetricsHub) ─────
class SnapshotPublisher final : public ny::domain::metrics::IMetricsPublisher {
public:
    explicit SnapshotPublisher(MobileServer* owner) : m_owner(owner) {}

    void setActive(const bool active) { m_active.store(active, std::memory_order_relaxed); }

    void detach() {
        std::lock_guard lock(m_mutex);
        m_owner = nullptr;
    }

    void publish(const ny::domain::metrics::MetricsSnapshot& snapshot) override {
        if (!m_active.load(std::memory_order_relaxed)) {
            return;   // nenhum cliente autenticado: custo zero (nem serializa)
        }
        const std::string json = ny::application::serialization::toJson(snapshot);
        QByteArray data(json.data(), static_cast<qsizetype>(json.size()));
        std::lock_guard lock(m_mutex);
        if (m_owner) {
            // Contexto = owner: se ele for destruído antes, o Qt descarta o evento.
            QMetaObject::invokeMethod(m_owner, [owner = m_owner, data = std::move(data)]() {
                owner->broadcastSnapshot(data);
            }, Qt::QueuedConnection);
        }
    }

private:
    std::mutex        m_mutex;
    MobileServer*     m_owner;
    std::atomic<bool> m_active{false};
};

namespace {

qint64 nowMs() {
    return QDateTime::currentMSecsSinceEpoch();
}

/// Só endereços que não saem da rede local (RFC1918, link-local, loopback, ULA).
bool isLocalPeer(QHostAddress address) {
    bool isV4 = false;
    const quint32 v4 = address.toIPv4Address(&isV4);   // também converte ::ffff:a.b.c.d
    if (isV4) {
        return (v4 >> 24) == 10                     // 10.0.0.0/8
            || (v4 >> 20) == ((172u << 4) | 1u)     // 172.16.0.0/12
            || (v4 >> 16) == ((192u << 8) | 168u)   // 192.168.0.0/16
            || (v4 >> 16) == ((169u << 8) | 254u)   // 169.254.0.0/16
            || (v4 >> 24) == 127;                   // loopback
    }
    if (address.protocol() == QAbstractSocket::IPv6Protocol) {
        if (address.isLoopback()) {
            return true;
        }
        const Q_IPV6ADDR a = address.toIPv6Address();
        if (a[0] == 0xFE && (a[1] & 0xC0) == 0x80) return true;   // fe80::/10
        if ((a[0] & 0xFE) == 0xFC) return true;                    // fc00::/7
    }
    return false;
}

bool isVirtualInterface(const QNetworkInterface& iface) {
    static const char* const kSkip[] = {"vEthernet", "VirtualBox", "VMware", "WSL", "Hyper-V", "Loopback",
                                        "docker", "veth", "virbr", "Bluetooth", "ZeroTier", "Tailscale"};
    const QString label = iface.humanReadableName() + QLatin1Char(' ') + iface.name();
    for (const char* s : kSkip) {
        if (label.contains(QLatin1String(s), Qt::CaseInsensitive)) {
            return true;
        }
    }
    return iface.type() == QNetworkInterface::Virtual || iface.type() == QNetworkInterface::Loopback;
}

QString localHostLabel() {
    QString name = QHostInfo::localHostName();
    const int dot = name.indexOf(QLatin1Char('.'));
    return dot > 0 ? name.left(dot) : name;
}

QJsonArray allowedIntervalsJson() {
    QJsonArray arr;
    for (const int ms : app::sampling::kAllowedIntervalsMs) {
        arr.append(ms);
    }
    return arr;
}

QString pairResultMessage(const PairingManager::Result r) {
    switch (r) {
    case PairingManager::Result::WindowClosed: return QStringLiteral("pairing is not open on the desktop");
    case PairingManager::Result::Invalid:      return QStringLiteral("invalid pin or code");
    case PairingManager::Result::LockedOut:    return QStringLiteral("too many attempts; pairing closed");
    case PairingManager::Result::Ok:           break;
    }
    return {};
}

constexpr int kMaxMessagesPerSecond = 20;
constexpr int kMaxPairAttemptsPerConnection = 3;

} // namespace

MobileServer::MobileServer(app::MonitorRuntime& runtime, MobileServerOptions options, QObject* parent)
    : QObject(parent)
    , m_runtime(runtime)
    , m_options(std::move(options))
    , m_pairing(std::make_unique<PairingManager>())
    , m_advertiser(std::make_unique<ServiceAdvertiser>())
    , m_desktopIntervalMs(runtime.sampleIntervalMs())
{
    connect(m_pairing.get(), &PairingManager::deviceRevoked, this, &MobileServer::onDeviceRevoked);
    connect(m_pairing.get(), &PairingManager::windowChanged, this, &MobileServer::stateChanged);
}

MobileServer::~MobileServer() {
    stop(QStringLiteral("shutdown"));
}

bool MobileServer::isEnabled() const {
    return PairingManager::openSettings()->value(QStringLiteral("mobile/enabled"), true).toBool();
}

void MobileServer::setEnabled(const bool enabled) {
    PairingManager::openSettings()->setValue(QStringLiteral("mobile/enabled"), enabled);
    if (enabled && !m_options.disabledByCli) {
        start();
    } else {
        stop(QStringLiteral("disabled"));
    }
    emit stateChanged();
}

void MobileServer::startIfEnabled() {
    if (m_options.disabledByCli) {
        qInfo().noquote() << "[Mobile] servidor desativado (--no-mobile)";
        return;
    }
    if (!isEnabled()) {
        qInfo().noquote() << "[Mobile] servidor desativado nas configurações";
        return;
    }
    start();
}

bool MobileServer::start() {
    if (m_ws && m_ws->isListening()) {
        return true;
    }
    m_ws = std::make_unique<WebSocketServer>(QString::fromLatin1(kPath));
    m_ws->setPeerFilter(&isLocalPeer);
    connect(m_ws.get(), &WebSocketServer::clientConnected, this, &MobileServer::onClientConnected);
    connect(m_ws.get(), &WebSocketServer::textMessageReceived, this, &MobileServer::onTextMessage);
    connect(m_ws.get(), &WebSocketServer::clientDisconnected, this, &MobileServer::onClientDisconnected);

    QHostAddress bind(QHostAddress::Any);
    if (!m_options.bindAddress.isEmpty() && !bind.setAddress(m_options.bindAddress)) {
        m_lastError = QStringLiteral("endereço inválido em --mobile-bind: %1").arg(m_options.bindAddress);
        qWarning().noquote() << "[Mobile]" << m_lastError;
        m_ws.reset();
        emit stateChanged();
        return false;
    }
    if (!m_options.bindAddress.isEmpty() && !isLocalPeer(bind)) {
        m_lastError = QStringLiteral("--mobile-bind precisa ser um endereço local/privado");
        qWarning().noquote() << "[Mobile]" << m_lastError;
        m_ws.reset();
        emit stateChanged();
        return false;
    }

    const quint16 first = m_options.port ? m_options.port : kDefaultPort;
    const int attempts = m_options.port ? 1 : kPortAttempts;
    bool ok = false;
    for (int i = 0; i < attempts && !ok; ++i) {
        ok = m_ws->listen(bind, static_cast<quint16>(first + i));
    }
    if (!ok) {
        m_lastError = QStringLiteral("não foi possível abrir a porta %1: %2").arg(first).arg(m_ws->errorString());
        qWarning().noquote() << "[Mobile]" << m_lastError;
        m_ws.reset();
        emit stateChanged();
        return false;
    }
    m_lastError.clear();

    m_publisher = std::make_shared<SnapshotPublisher>(this);
    if (const auto hub = m_runtime.metricsHub()) {
        hub->addPublisher(m_publisher);
    }
    qInfo().noquote() << "[Mobile] servidor ouvindo em" << bind.toString() << "porta" << m_ws->serverPort()
                      << "caminho" << kPath;
    advertise();
    if (!m_keepaliveTimer) {
        m_keepaliveTimer = new QTimer(this);
        m_keepaliveTimer->setInterval(15000);
        connect(m_keepaliveTimer, &QTimer::timeout, this, &MobileServer::sendKeepalivePings);
    }
    m_keepaliveTimer->start();
    emit stateChanged();
    return true;
}

void MobileServer::sendKeepalivePings() {
    if (!m_ws) {
        return;
    }
    // Ping da aplicação (JSON), não o frame de controle RFC 6455 — clientes
    // antigos (Android 4.x / HP 7.1) encerram a ligação ao receber opcode 0x9.
    for (auto it = m_clients.cbegin(); it != m_clients.cend(); ++it) {
        send(it.key(), QJsonObject{
            {QStringLiteral("type"), QStringLiteral("ping")},
            {QStringLiteral("serverTs"), QDateTime::currentMSecsSinceEpoch()},
        });
    }
}

void MobileServer::stop(const QString& reason) {
    if (m_keepaliveTimer) {
        m_keepaliveTimer->stop();
    }
#if defined(Q_OS_MACOS)
    syncMacFrequencyConsumer(0);
#endif

    if (!m_ws) {
        return;
    }
    m_advertiser->stop();
    const QJsonObject bye{{QStringLiteral("type"), QStringLiteral("bye")}, {QStringLiteral("reason"), reason}};
    for (auto it = m_clients.cbegin(); it != m_clients.cend(); ++it) {
        if (it->authenticated) {
            send(it.key(), bye);
        }
    }
    if (m_publisher) {
        m_publisher->setActive(false);
        m_publisher->detach();
        if (const auto hub = m_runtime.metricsHub()) {
            hub->removePublisher(m_publisher.get());
        }
        m_publisher.reset();
    }
    std::unique_ptr<WebSocketServer> ws = std::move(m_ws);
    ws->disconnect(this);
    ws->close();
    ws.reset();
    const bool hadClients = !m_clients.isEmpty();
    m_clients.clear();
    // Sem clientes: volta o desktop ao intervalo dele.
    if (m_runtime.sampleIntervalMs() != m_desktopIntervalMs) {
        m_runtime.setSampleIntervalMs(m_desktopIntervalMs);
    }
    qInfo().noquote() << "[Mobile] servidor parado:" << reason;
    if (hadClients) {
        emit clientsChanged();
    }
    emit stateChanged();
}

void MobileServer::recoverAfterNetworkOrPowerChange() {
    if (!isEnabled() || m_options.disabledByCli) {
        return;
    }
    if (!isRunning()) {
        qInfo().noquote() << "[Mobile] recuperando servidor após sleep/rede";
        start();
        return;
    }
    advertise();
}

void MobileServer::advertise() {
    if (!m_ws) {
        return;
    }
    // Bind explícito (ex.: 127.0.0.1 em testes): não anuncia na rede. NY_MOBILE_MDNS_TEST=1
    // força o anúncio para testar a descoberta sem abrir porta na LAN (só desenvolvimento).
    if (!m_options.bindAddress.isEmpty() && qEnvironmentVariable("NY_MOBILE_MDNS_TEST") != QLatin1String("1")) {
        qInfo().noquote() << "[Mobile] mDNS não anunciado (bind explícito" << m_options.bindAddress << ")";
        return;
    }
    const QString machine = localHostLabel();
    // IPs já filtrados (sem adaptadores virtuais): o Windows pode responder <pc>.local com o
    // endereço de um vEthernet/Hyper-V, então o app deve preferir esta lista.
    QStringList ips;
    for (const QString& h : hosts()) {
        if (!h.endsWith(QLatin1String(".local"))) {
            ips << h;
        }
    }
    QString ipList = ips.join(QLatin1Char(','));
    while (ipList.size() > 200 && ips.size() > 1) {   // limite de 255 bytes por string TXT
        ips.removeLast();
        ipList = ips.join(QLatin1Char(','));
    }
    QList<QPair<QString, QString>> txt{
        {QStringLiteral("app"), QStringLiteral("nyfm")},
        {QStringLiteral("ver"), QCoreApplication::applicationVersion()},
        {QStringLiteral("proto"), QString::number(kProtocolVersion)},
        {QStringLiteral("schema"), QString::number(kSchemaVersion)},
        {QStringLiteral("path"), QString::fromLatin1(kPath)},
        {QStringLiteral("id"), m_pairing->serverId()},
        {QStringLiteral("name"), machine},
    };
    if (!ipList.isEmpty()) {
        txt.push_back({QStringLiteral("hosts"), ipList});
    }
    m_advertiser->start(QStringLiteral("NyFusion Monitor (%1)").arg(machine), m_ws->serverPort(), txt);
}

bool MobileServer::isRunning() const {
    return m_ws && m_ws->isListening();
}

quint16 MobileServer::port() const {
    return isRunning() ? m_ws->serverPort() : 0;
}

QString MobileServer::statusText() const {
    if (m_options.disabledByCli) {
        return QStringLiteral("Desativado nesta sessão (--no-mobile)");
    }
    if (!isRunning()) {
        return m_lastError.isEmpty() ? QStringLiteral("Servidor parado") : QStringLiteral("Erro: ") + m_lastError;
    }
    int authed = 0;
    for (const Client& c : m_clients) {
        authed += c.authenticated ? 1 : 0;
    }
    return QStringLiteral("Ouvindo na porta %1 · %2 dispositivo(s) conectado(s) · intervalo %3 ms")
        .arg(port()).arg(authed).arg(m_runtime.sampleIntervalMs());
}

QString MobileServer::discoveryStatus() const {
    return m_advertiser->status();
}

QStringList MobileServer::hosts() const {
    QStringList list;
    if (!m_options.bindAddress.isEmpty()) {
        list << m_options.bindAddress;
        return list;
    }
    for (const QNetworkInterface& iface : QNetworkInterface::allInterfaces()) {
        const auto flags = iface.flags();
        if (!flags.testFlag(QNetworkInterface::IsUp) || !flags.testFlag(QNetworkInterface::IsRunning)
            || isVirtualInterface(iface)) {
            continue;
        }
        for (const QNetworkAddressEntry& entry : iface.addressEntries()) {
            const QHostAddress ip = entry.ip();
            if (ip.protocol() == QAbstractSocket::IPv4Protocol && !ip.isLoopback() && isLocalPeer(ip)
                && !ip.isLinkLocal()) {
                list << ip.toString();
            }
        }
    }
    list.removeDuplicates();
    list << localHostLabel() + QStringLiteral(".local");
    return list;
}

QStringList MobileServer::urls() const {
    QStringList list;
    if (!isRunning()) {
        return list;
    }
    for (const QString& h : hosts()) {
        list << QStringLiteral("ws://%1:%2%3").arg(h).arg(port()).arg(QString::fromLatin1(kPath));
    }
    return list;
}

QString MobileServer::pairingQrPayload() const {
    if (!isRunning() || !m_pairing->isWindowOpen()) {
        return {};
    }
    QJsonObject o;
    o.insert(QStringLiteral("v"), 1);
    o.insert(QStringLiteral("app"), QStringLiteral("nyfm"));
    o.insert(QStringLiteral("name"), localHostLabel());
    o.insert(QStringLiteral("serverId"), m_pairing->serverId());
    o.insert(QStringLiteral("hosts"), QJsonArray::fromStringList(hosts()));
    o.insert(QStringLiteral("port"), port());
    o.insert(QStringLiteral("path"), QString::fromLatin1(kPath));
    o.insert(QStringLiteral("code"), m_pairing->pairCode());
    o.insert(QStringLiteral("exp"), m_pairing->windowExpiresAt().toMSecsSinceEpoch());
    return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));
}

QList<MobileServer::ClientInfo> MobileServer::connectedClients() const {
    QList<ClientInfo> list;
    for (auto it = m_clients.cbegin(); it != m_clients.cend(); ++it) {
        if (it->authenticated) {
            list.push_back({it->deviceId, it->deviceName,
                            m_ws ? m_ws->peerAddress(it.key()).toString() : QString(), it->requestedIntervalMs});
        }
    }
    return list;
}

// ── Conexões ─────────────────────────────────────────────────────────────────

void MobileServer::onClientConnected(const quint64 id) {
    m_clients.insert(id, Client{});
    QJsonObject hello;
    hello.insert(QStringLiteral("type"), QStringLiteral("hello"));
    hello.insert(QStringLiteral("protocol"), kProtocolVersion);
    hello.insert(QStringLiteral("schema"), kSchemaVersion);
    hello.insert(QStringLiteral("app"), QStringLiteral("NyFusion Monitor"));
    hello.insert(QStringLiteral("appVersion"), QCoreApplication::applicationVersion());
    hello.insert(QStringLiteral("machine"), localHostLabel());
    hello.insert(QStringLiteral("serverId"), m_pairing->serverId());
    hello.insert(QStringLiteral("auth"), QJsonArray{QStringLiteral("token"), QStringLiteral("pin"), QStringLiteral("code")});
    hello.insert(QStringLiteral("pairingOpen"), m_pairing->isWindowOpen());
    hello.insert(QStringLiteral("intervalsMs"), allowedIntervalsJson());
    hello.insert(QStringLiteral("defaultIntervalMs"), app::sampling::kDefaultIntervalMs);
    hello.insert(QStringLiteral("currentIntervalMs"), m_runtime.sampleIntervalMs());
    hello.insert(QStringLiteral("authTimeoutMs"), kAuthTimeoutMs);
    send(id, hello);

    QTimer::singleShot(kAuthTimeoutMs, this, [this, id]() {
        const auto it = m_clients.constFind(id);
        if (it != m_clients.constEnd() && !it->authenticated) {
            sendError(id, QStringLiteral("NOT_AUTHENTICATED"), QStringLiteral("authentication timeout"), true, 4408);
        }
    });
}

void MobileServer::onClientDisconnected(const quint64 id) {
    const auto it = m_clients.find(id);
    if (it == m_clients.end()) {
        return;
    }
    const bool wasAuthed = it->authenticated;
    const bool voted = it->requestedIntervalMs > 0;
    if (wasAuthed) {
        qInfo().noquote() << "[Mobile] dispositivo desconectado:" << it->deviceName;
    }
    m_clients.erase(it);
    if (wasAuthed) {
        updatePublisherState();
        if (voted) {
            recomputeInterval(QStringLiteral("client-disconnected"));
        }
        emit clientsChanged();
#if defined(Q_OS_MACOS)
    {
        int authed = 0;
        for (const auto& cl : m_clients) {
            if (cl.authenticated) ++authed;
        }
        syncMacFrequencyConsumer(authed);
    }
#endif

        emit stateChanged();
    }
}

void MobileServer::onTextMessage(const quint64 id, const QByteArray& utf8) {
    auto it = m_clients.find(id);
    if (it == m_clients.end()) {
        return;
    }
    Client& c = *it;

    // Limite simples de taxa: protege a thread principal de um cliente abusivo.
    const qint64 now = nowMs();
    if (now - c.rateWindowStartMs >= 1000) {
        c.rateWindowStartMs = now;
        c.rateCount = 0;
    }
    if (++c.rateCount > kMaxMessagesPerSecond) {
        sendError(id, QStringLiteral("BAD_MESSAGE"), QStringLiteral("too many messages"), true, 4400);
        return;
    }

    QJsonParseError perr{};
    const QJsonDocument doc = QJsonDocument::fromJson(utf8, &perr);
    if (perr.error != QJsonParseError::NoError || !doc.isObject()) {
        sendError(id, QStringLiteral("BAD_MESSAGE"), QStringLiteral("message must be a JSON object"), false);
        return;
    }
    const QJsonObject msg = doc.object();
    const QString type = msg.value(QStringLiteral("type")).toString();

    if (type == QLatin1String("hello"))       { handleHello(id, c, msg); return; }
    if (type == QLatin1String("ping"))        { handlePing(id, msg); return; }
    if (type == QLatin1String("pong"))        { return; }   // resposta ao ping JSON do servidor; lastSeen já no WebSocket
    if (type == QLatin1String("pair"))        { handlePair(id, c, msg); return; }
    if (type == QLatin1String("auth"))        { handleAuth(id, c, msg); return; }

    if (!c.authenticated) {
        sendError(id, QStringLiteral("NOT_AUTHENTICATED"), QStringLiteral("authenticate first (auth or pair)"), true, 4401);
        return;
    }
    if (type == QLatin1String("setInterval")) { handleSetInterval(id, c, msg); return; }
    if (type == QLatin1String("getSnapshot")) { handleGetSnapshot(id, msg); return; }
    if (type == QLatin1String("unpair"))      { handleUnpair(id, c); return; }

    sendError(id, QStringLiteral("BAD_MESSAGE"), QStringLiteral("unknown message type: ") + type.left(40), false,
              0, msg.value(QStringLiteral("id")));
}

// ── Mensagens ────────────────────────────────────────────────────────────────

void MobileServer::handleHello(const quint64 id, Client& c, const QJsonObject& msg) {
    c.clientName = msg.value(QStringLiteral("client")).toString().left(64);
    const QJsonValue proto = msg.value(QStringLiteral("protocol"));
    if (!proto.isUndefined() && proto.toInt(-1) != kProtocolVersion) {
        sendError(id, QStringLiteral("UNSUPPORTED_PROTOCOL"),
                  QStringLiteral("server speaks protocol %1").arg(kProtocolVersion), true, 4406);
    }
}

void MobileServer::handlePing(const quint64 id, const QJsonObject& msg) {
    QJsonObject pong{{QStringLiteral("type"), QStringLiteral("pong")}, {QStringLiteral("serverTs"), nowMs()}};
    if (msg.contains(QStringLiteral("id"))) pong.insert(QStringLiteral("id"), msg.value(QStringLiteral("id")));
    if (msg.contains(QStringLiteral("t")))  pong.insert(QStringLiteral("t"), msg.value(QStringLiteral("t")));
    send(id, pong);
}

void MobileServer::handlePair(const quint64 id, Client& c, const QJsonObject& msg) {
    if (c.authenticated) {
        sendError(id, QStringLiteral("ALREADY_AUTHENTICATED"), QStringLiteral("already authenticated"), false);
        return;
    }
    const QString method = msg.value(QStringLiteral("method")).toString();
    PairingManager::Result result;
    if (method == QLatin1String("pin")) {
        result = m_pairing->verifyPin(msg.value(QStringLiteral("pin")).toString());
    } else if (method == QLatin1String("code")) {
        result = m_pairing->verifyCode(msg.value(QStringLiteral("code")).toString());
    } else {
        sendError(id, QStringLiteral("BAD_MESSAGE"), QStringLiteral("method must be \"pin\" or \"code\""), false);
        return;
    }

    if (result == PairingManager::Result::Ok) {
        const PairingManager::Issued issued = m_pairing->registerDevice(msg.value(QStringLiteral("deviceName")).toString());
        const QString name = msg.value(QStringLiteral("deviceName")).toString().trimmed().left(64);
        completeAuth(id, c, issued.deviceId, name.isEmpty() ? QStringLiteral("Dispositivo") : name, issued.token, true);
        return;
    }
    if (result == PairingManager::Result::WindowClosed) {
        sendError(id, QStringLiteral("PAIRING_CLOSED"), pairResultMessage(result), false);
        return;
    }
    ++c.failedPairAttempts;
    const bool fatal = result == PairingManager::Result::LockedOut
                    || c.failedPairAttempts >= kMaxPairAttemptsPerConnection;
    qInfo().noquote() << "[Mobile] tentativa de pareamento inválida de" << m_ws->peerAddress(id).toString();
    sendError(id, QStringLiteral("PAIRING_FAILED"), pairResultMessage(result), fatal, fatal ? 4401 : 0);
}

void MobileServer::handleAuth(const quint64 id, Client& c, const QJsonObject& msg) {
    if (c.authenticated) {
        sendError(id, QStringLiteral("ALREADY_AUTHENTICATED"), QStringLiteral("already authenticated"), false);
        return;
    }
    if (msg.value(QStringLiteral("method")).toString(QStringLiteral("token")) != QLatin1String("token")) {
        sendError(id, QStringLiteral("BAD_MESSAGE"), QStringLiteral("auth method must be \"token\""), false);
        return;
    }
    const QString deviceId = msg.value(QStringLiteral("deviceId")).toString();
    const QString token = msg.value(QStringLiteral("token")).toString();
    const auto name = m_pairing->verifyToken(deviceId, token);
    if (!name) {
        qInfo().noquote() << "[Mobile] token rejeitado de" << m_ws->peerAddress(id).toString();
        sendError(id, QStringLiteral("AUTH_FAILED"), QStringLiteral("unknown device or invalid token; pair again"), true, 4401);
        return;
    }
    completeAuth(id, c, deviceId, *name, {}, false);
}

void MobileServer::completeAuth(const quint64 id, Client& c, const QString& deviceId, const QString& deviceName,
                                const QString& token, const bool newPairing) {
    // Mesmo dispositivo reconectando: a conexão antiga é substituída.
    QList<quint64> replaced;
    int authed = 0;
    for (auto it = m_clients.cbegin(); it != m_clients.cend(); ++it) {
        if (it.key() == id || !it->authenticated) continue;
        if (it->deviceId == deviceId) replaced << it.key();
        else ++authed;
    }
    if (authed >= kMaxAuthenticatedClients) {
        sendError(id, QStringLiteral("TOO_MANY_CLIENTS"),
                  QStringLiteral("at most %1 devices at the same time").arg(kMaxAuthenticatedClients), true, 4429);
        return;
    }
    c.authenticated = true;
    c.deviceId = deviceId;
    c.deviceName = deviceName;

    QJsonObject ok;
    ok.insert(QStringLiteral("type"), QStringLiteral("authOk"));
    ok.insert(QStringLiteral("deviceId"), deviceId);
    ok.insert(QStringLiteral("deviceName"), deviceName);
    ok.insert(QStringLiteral("newPairing"), newPairing);
    if (newPairing) {
        ok.insert(QStringLiteral("token"), token);
    }
    ok.insert(QStringLiteral("serverId"), m_pairing->serverId());
    ok.insert(QStringLiteral("intervalMs"), m_runtime.sampleIntervalMs());
    ok.insert(QStringLiteral("intervalsMs"), allowedIntervalsJson());
    send(id, ok);
    qInfo().noquote() << "[Mobile] dispositivo autenticado:" << deviceName
                      << (newPairing ? "(novo pareamento)" : "(token)");

    // Dados imediatos: o app não precisa esperar o próximo tick.
    if (const auto hub = m_runtime.metricsHub()) {
        const std::string json = ny::application::serialization::toJson(hub->latest());
        m_ws->sendText(id, snapshotMessage(QByteArray(json.data(), static_cast<qsizetype>(json.size()))));
    }

    for (const quint64 old : replaced) {
        m_clients[old].authenticated = false;   // não conta mais nem recebe snapshots
        m_ws->closeClient(old, 4409, "replaced by a newer connection");
    }
    updatePublisherState();
    emit clientsChanged();
    emit stateChanged();
#if defined(Q_OS_MACOS)
    {
        int live = 0;
        for (const auto& cl : m_clients) {
            if (cl.authenticated) ++live;
        }
        syncMacFrequencyConsumer(live);
    }
#endif
}

void MobileServer::handleSetInterval(const quint64 id, Client& c, const QJsonObject& msg) {
    const QJsonValue reqId = msg.value(QStringLiteral("id"));
    const QJsonValue v = msg.value(QStringLiteral("intervalMs"));
    const int requested = v.isDouble() ? v.toInt(-1) : -1;
    if (!v.isDouble() || static_cast<double>(requested) != v.toDouble() || !app::sampling::isAllowedInterval(requested)) {
        QJsonObject err{{QStringLiteral("type"), QStringLiteral("error")},
                        {QStringLiteral("code"), QStringLiteral("INVALID_INTERVAL")},
                        {QStringLiteral("message"), QStringLiteral("intervalMs must be one of intervalsMs")},
                        {QStringLiteral("fatal"), false},
                        {QStringLiteral("intervalsMs"), allowedIntervalsJson()}};
        if (!reqId.isUndefined()) err.insert(QStringLiteral("id"), reqId);
        send(id, err);
        return;
    }
    c.requestedIntervalMs = requested;
    recomputeInterval(QStringLiteral("client-request"));
    QJsonObject ack{{QStringLiteral("type"), QStringLiteral("intervalAck")},
                    {QStringLiteral("requestedMs"), requested},
                    {QStringLiteral("effectiveMs"), m_runtime.sampleIntervalMs()}};
    if (!reqId.isUndefined()) ack.insert(QStringLiteral("id"), reqId);
    send(id, ack);
    emit clientsChanged();
}

void MobileServer::recomputeInterval(const QString& reason) {
    int target = 0;
    for (const Client& c : m_clients) {
        if (c.authenticated && c.requestedIntervalMs > 0 && (target == 0 || c.requestedIntervalMs < target)) {
            target = c.requestedIntervalMs;
        }
    }
    if (target == 0) {
        target = m_desktopIntervalMs;
    }
    if (target == m_runtime.sampleIntervalMs()) {
        return;
    }
    m_runtime.setSampleIntervalMs(target);
    const QJsonObject changed{{QStringLiteral("type"), QStringLiteral("intervalChanged")},
                              {QStringLiteral("effectiveMs"), m_runtime.sampleIntervalMs()},
                              {QStringLiteral("reason"), reason}};
    for (auto it = m_clients.cbegin(); it != m_clients.cend(); ++it) {
        if (it->authenticated) {
            send(it.key(), changed);
        }
    }
    emit stateChanged();
}

void MobileServer::handleGetSnapshot(const quint64 id, const QJsonObject& msg) {
    const auto hub = m_runtime.metricsHub();
    if (!hub) {
        return;
    }
    const std::string json = ny::application::serialization::toJson(hub->latest());
    m_ws->sendText(id, snapshotMessage(QByteArray(json.data(), static_cast<qsizetype>(json.size())),
                                       msg.value(QStringLiteral("id"))));
}

void MobileServer::handleUnpair(const quint64 id, Client& c) {
    const QString deviceId = c.deviceId;
    c.authenticated = false;   // evita o DEVICE_REVOKED de onDeviceRevoked para esta conexão
    send(id, QJsonObject{{QStringLiteral("type"), QStringLiteral("unpaired")}, {QStringLiteral("deviceId"), deviceId}});
    m_ws->closeClient(id, 1000, "unpaired");
    m_pairing->revoke(deviceId);
    updatePublisherState();
    recomputeInterval(QStringLiteral("client-disconnected"));
    emit clientsChanged();
}

void MobileServer::onDeviceRevoked(const QString& deviceId) {
    QList<quint64> ids;
    for (auto it = m_clients.cbegin(); it != m_clients.cend(); ++it) {
        if (it->authenticated && it->deviceId == deviceId) ids << it.key();
    }
    for (const quint64 id : ids) {
        m_clients[id].authenticated = false;
        sendError(id, QStringLiteral("DEVICE_REVOKED"), QStringLiteral("this device was removed on the desktop"), true, 4403);
    }
    if (!ids.isEmpty()) {
        updatePublisherState();
        recomputeInterval(QStringLiteral("client-disconnected"));
        emit clientsChanged();
    }
}

// ── Envio ────────────────────────────────────────────────────────────────────


void MobileServer::broadcastSnapshot(const QByteArray& dataJson) {
    if (!m_ws) {
        return;
    }
    const QByteArray message = snapshotMessage(dataJson);   // serializado uma vez por tick
    for (auto it = m_clients.cbegin(); it != m_clients.cend(); ++it) {
        if (it->authenticated) {
            m_ws->sendText(it.key(), message);
        }
    }
}

QByteArray MobileServer::snapshotMessage(const QByteArray& dataJson, const QJsonValue& id) const {
    QByteArray out;
    out.reserve(dataJson.size() + 64);
    out += "{\"type\":\"snapshot\",\"intervalMs\":";
    out += QByteArray::number(m_runtime.sampleIntervalMs());
    if (id.isDouble() || id.isString()) {
        out += ",\"id\":";
        out += QJsonDocument(QJsonArray{id}).toJson(QJsonDocument::Compact).mid(1).chopped(1);
    }
    out += ",\"data\":";
    out += dataJson;
    out += '}';
    return out;
}

void MobileServer::send(const quint64 id, const QJsonObject& msg) {
    if (m_ws) {
        m_ws->sendText(id, QJsonDocument(msg).toJson(QJsonDocument::Compact));
    }
}

void MobileServer::sendError(const quint64 id, const QString& code, const QString& message, const bool fatal,
                             const int closeCode, const QJsonValue& requestId) {
    QJsonObject err{{QStringLiteral("type"), QStringLiteral("error")},
                    {QStringLiteral("code"), code},
                    {QStringLiteral("message"), message},
                    {QStringLiteral("fatal"), fatal}};
    if (!requestId.isUndefined() && !requestId.isNull()) {
        err.insert(QStringLiteral("id"), requestId);
    }
    send(id, err);
    if (fatal && m_ws) {
        m_ws->closeClient(id, static_cast<quint16>(closeCode ? closeCode : 4400), code.toLatin1());
    }
}

void MobileServer::updatePublisherState() {
    bool any = false;
    for (const Client& c : m_clients) {
        any = any || c.authenticated;
    }
    if (m_publisher) {
        m_publisher->setActive(any);
    }
}

} // namespace ny::ui::remote