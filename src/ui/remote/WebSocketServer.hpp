#pragma once
/**
 * @file WebSocketServer.hpp
 * @author Marcos Henrique
 * @date 30/11/2026
 * @brief Servidor WebSocket mínimo (RFC 6455) sobre QTcpServer, sem dependências
 *        além do Qt Network (o módulo Qt WebSockets não faz parte da instalação).
 *
 * Escopo deliberadamente pequeno: mensagens de texto UTF-8, ping/pong, close,
 * fragmentação de entrada, limites de tamanho e de clientes. Sem extensões
 * (permessage-deflate) e sem TLS (uso só em rede local, ver docs/mobile-protocol.md).
 * Tudo roda no event loop da thread que cria o objeto: nenhuma thread extra.
 */
#ifndef NY_FUSION_MONITOR_WEBSOCKET_SERVER_HPP
#define NY_FUSION_MONITOR_WEBSOCKET_SERVER_HPP

#include <functional>

#include <QByteArray>
#include <QElapsedTimer>
#include <QHash>
#include <QHostAddress>
#include <QObject>
#include <QString>
#include <QTimer>

class QTcpServer;
class QTcpSocket;

namespace ny::ui::remote {

class WebSocketServer final : public QObject {
    Q_OBJECT

public:
    struct Limits final {
        int    maxConnections{8};              ///< sockets simultâneos (inclui não autenticados)
        qint64 maxMessageBytes{64 * 1024};     ///< mensagem do cliente (após remontar fragmentos)
        int    maxHeaderBytes{8 * 1024};
        int    handshakeTimeoutMs{5000};
        int    pingIntervalMs{15000};          ///< intervalo do timer de liveness (sem ping RFC proativo)
        int    idleTimeoutMs{45000};           ///< sem tráfego de ENTRADA do cliente → derruba (sendText não renova)
        qint64 maxPendingWriteBytes{512 * 1024}; ///< cliente lento: descarta mensagens novas
    };

    explicit WebSocketServer(QString path, QObject* parent = nullptr);
    ~WebSocketServer() override;

    void setLimits(const Limits& limits) { m_limits = limits; }
    /// Filtro de endereço remoto (ex.: só rede local). Rejeitado = conexão abortada.
    void setPeerFilter(std::function<bool(const QHostAddress&)> filter) { m_peerFilter = std::move(filter); }

    bool listen(const QHostAddress& address, quint16 port);
    void close();
    [[nodiscard]] bool isListening() const;
    [[nodiscard]] quint16 serverPort() const;
    [[nodiscard]] QString errorString() const;

    /// Envia texto; retorna false se o cliente não existe ou está com fila cheia (descartado).
    bool sendText(quint64 clientId, const QByteArray& utf8);
    /// Fecha com código/razão (RFC 6455 §7.4). O socket cai após o handshake de close (≤2 s).
    void closeClient(quint64 clientId, quint16 code, const QByteArray& reason = {});
    [[nodiscard]] QHostAddress peerAddress(quint64 clientId) const;
    [[nodiscard]] int connectionCount() const { return static_cast<int>(m_clients.size()); }

signals:
    void clientConnected(quint64 clientId);
    void textMessageReceived(quint64 clientId, const QByteArray& utf8);
    void clientDisconnected(quint64 clientId);

private:
    struct Client final {
        QTcpSocket*   socket{nullptr};
        bool          upgraded{false};
        bool          closing{false};
        QByteArray    buffer;
        QByteArray    fragments;
        int           fragmentOpcode{0};
        QElapsedTimer lastSeen;
    };

    void onNewConnection();
    void onReadyRead(quint64 clientId);
    void onDisconnected(quint64 clientId);
    bool processHandshake(quint64 clientId, Client& client);
    void processFrames(quint64 clientId, Client& client);
    void sendFrame(Client& client, int opcode, const QByteArray& payload);
    void failConnection(quint64 clientId, quint16 code, const QByteArray& reason);
    void onHeartbeat();

    QString m_path;
    Limits m_limits;
    std::function<bool(const QHostAddress&)> m_peerFilter;
    QTcpServer* m_server{nullptr};
    QHash<quint64, Client> m_clients;
    quint64 m_nextId{1};
    QTimer m_heartbeat;
};

} // namespace ny::ui::remote

#endif // NY_FUSION_MONITOR_WEBSOCKET_SERVER_HPP