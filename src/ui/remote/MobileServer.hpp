#pragma once
/**
 * @file MobileServer.hpp
 * @author Marcos Henrique
 * @date 30/11/2026
 * @brief Servidor LAN para o app mobile: WebSocket + protocolo "nyfm" v1.
 *
 * Especificação completa em docs/mobile-protocol.md. Resumo:
 * - ws://<ip-do-pc>:47800/nyfm (porta 47800..47809), só aceita pares de redes
 *   privadas/link-local/loopback; nada de UPnP nem regra de firewall automática.
 * - Pareamento por PIN de 6 dígitos ou código de uso único (QR) enquanto a janela de
 *   pareamento está aberta; depois, autenticação por token do dispositivo.
 * - Cliente autenticado recebe "snapshot" a cada amostra; pode pedir o intervalo
 *   (500/750/1000/1500/2000 ms). O intervalo efetivo é o menor pedido entre os
 *   clientes conectados (ou o padrão do desktop sem clientes) e é aplicado ao
 *   MonitorRuntime inteiro — não é só um limitador de envio.
 * - Publicação: o adaptador IMetricsPublisher roda na thread de coleta, serializa o
 *   snapshot uma vez e agenda o envio na thread principal (sem threads novas).
 */
#ifndef NY_FUSION_MONITOR_MOBILE_SERVER_HPP
#define NY_FUSION_MONITOR_MOBILE_SERVER_HPP

#include <memory>

#include <QByteArray>
#include <QHash>
#include <QHostAddress>
#include <QJsonObject>
#include <QObject>
#include <QStringList>
#include <QTimer>

namespace ny::ui::app {
class MonitorRuntime;
}

namespace ny::ui::remote {

class WebSocketServer;
class PairingManager;
class ServiceAdvertiser;
class SnapshotPublisher;

struct MobileServerOptions final {
    bool    disabledByCli{false};   ///< --no-mobile: não inicia nesta sessão
    quint16 port{0};                ///< --mobile-port (0 = 47800..47809)
    QString bindAddress;            ///< --mobile-bind (vazio = todas as interfaces)
};

class MobileServer final : public QObject {
    Q_OBJECT

public:
    static constexpr int     kProtocolVersion = 1;
    static constexpr int     kSchemaVersion = 1;
    static constexpr quint16 kDefaultPort = 47800;
    static constexpr int     kPortAttempts = 10;
    static constexpr int     kMaxAuthenticatedClients = 4;
    static constexpr int     kAuthTimeoutMs = 10000;
    static constexpr const char* kPath = "/nyfm";

    struct ClientInfo final {
        QString deviceId;
        QString deviceName;
        QString address;
        int     requestedIntervalMs{0};
    };

    MobileServer(app::MonitorRuntime& runtime, MobileServerOptions options, QObject* parent = nullptr);
    ~MobileServer() override;

    MobileServer(const MobileServer&) = delete;
    MobileServer& operator=(const MobileServer&) = delete;

    /// Inicia se estiver habilitado (configuração mobile/enabled e sem --no-mobile).
    void startIfEnabled();

    [[nodiscard]] bool isEnabled() const;      ///< preferência persistida
    void setEnabled(bool enabled);             ///< persiste e inicia/para
    [[nodiscard]] bool isDisabledByCli() const { return m_options.disabledByCli; }

    [[nodiscard]] bool isRunning() const;
    [[nodiscard]] quint16 port() const;
    [[nodiscard]] QString statusText() const;
    [[nodiscard]] QString discoveryStatus() const;

    /// Endereços para o celular (IPv4 privados das interfaces físicas + <pc>.local).
    [[nodiscard]] QStringList hosts() const;
    [[nodiscard]] QStringList urls() const;
    /// JSON compacto do QR (válido só com o pareamento aberto; vazio caso contrário).
    [[nodiscard]] QString pairingQrPayload() const;

    [[nodiscard]] PairingManager& pairing() const { return *m_pairing; }
    [[nodiscard]] QList<ClientInfo> connectedClients() const;

    /// Reanuncia o mDNS e, se o socket tiver caído, tenta ouvir de novo
    /// (sleep/wake ou troca de rede). Não derruba clientes já ligados.
    void recoverAfterNetworkOrPowerChange();

signals:
    void stateChanged();
    void clientsChanged();

private:
    friend class SnapshotPublisher;   // entrega snapshots via broadcastSnapshot (thread principal)

    struct Client final {
        bool    authenticated{false};
        QString deviceId;
        QString deviceName;
        QString clientName;
        int     requestedIntervalMs{0};
        int     failedPairAttempts{0};
        qint64  rateWindowStartMs{0};
        int     rateCount{0};
    };

    bool start();
    void stop(const QString& reason);

    void onClientConnected(quint64 id);
    void onTextMessage(quint64 id, const QByteArray& utf8);
    void onClientDisconnected(quint64 id);

    void handleHello(quint64 id, Client& c, const QJsonObject& msg);
    void handlePair(quint64 id, Client& c, const QJsonObject& msg);
    void handleAuth(quint64 id, Client& c, const QJsonObject& msg);
    void handleSetInterval(quint64 id, Client& c, const QJsonObject& msg);
    void handleGetSnapshot(quint64 id, const QJsonObject& msg);
    void handlePing(quint64 id, const QJsonObject& msg);
    void handleUnpair(quint64 id, Client& c);

    void completeAuth(quint64 id, Client& c, const QString& deviceId, const QString& deviceName,
                      const QString& token, bool newPairing);
    void onDeviceRevoked(const QString& deviceId);
    void recomputeInterval(const QString& reason);

    void broadcastSnapshot(const QByteArray& dataJson);
    [[nodiscard]] QByteArray snapshotMessage(const QByteArray& dataJson, const QJsonValue& id = {}) const;
    void send(quint64 id, const QJsonObject& msg);
    void sendError(quint64 id, const QString& code, const QString& message, bool fatal,
                   int closeCode = 0, const QJsonValue& requestId = {});
    void updatePublisherState();
    void advertise();

    app::MonitorRuntime&                 m_runtime;
    MobileServerOptions                  m_options;
    std::unique_ptr<PairingManager>      m_pairing;
    std::unique_ptr<WebSocketServer>     m_ws;
    std::unique_ptr<ServiceAdvertiser>   m_advertiser;
    std::shared_ptr<SnapshotPublisher>   m_publisher;
    QHash<quint64, Client>               m_clients;
    int                                  m_desktopIntervalMs;
    QString                              m_lastError;
    QTimer*                              m_keepaliveTimer{nullptr};
    void sendKeepalivePings();
};

} // namespace ny::ui::remote

#endif // NY_FUSION_MONITOR_MOBILE_SERVER_HPP