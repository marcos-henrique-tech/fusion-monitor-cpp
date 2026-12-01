/**
 * @file WebSocketServer.cpp
 * @author Marcos Henrique
 * @date 30/11/2026
 */
#include "WebSocketServer.hpp"

#include <QCryptographicHash>
#include <QDebug>
#include <QStringDecoder>
#include <QTcpServer>
#include <QTcpSocket>

namespace ny::ui::remote {

namespace {

constexpr int kOpContinuation = 0x0;
constexpr int kOpText = 0x1;
constexpr int kOpBinary = 0x2;
constexpr int kOpClose = 0x8;
constexpr int kOpPing = 0x9;
constexpr int kOpPong = 0xA;

const QByteArray kWsGuid = QByteArrayLiteral("258EAFA5-E914-47DA-95CA-C5AB0DC85B11");

QByteArray httpResponse(const QByteArray& status) {
    return "HTTP/1.1 " + status + "\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
}

bool isValidUtf8(const QByteArray& bytes) {
    QStringDecoder decoder(QStringDecoder::Utf8);
    (void)decoder.decode(bytes);
    return !decoder.hasError();
}

} // namespace

WebSocketServer::WebSocketServer(QString path, QObject* parent)
    : QObject(parent)
    , m_path(std::move(path))
    , m_server(new QTcpServer(this))
{
    m_server->setMaxPendingConnections(m_limits.maxConnections);
    connect(m_server, &QTcpServer::newConnection, this, &WebSocketServer::onNewConnection);
    connect(&m_heartbeat, &QTimer::timeout, this, &WebSocketServer::onHeartbeat);
}

WebSocketServer::~WebSocketServer() {
    close();
}

bool WebSocketServer::listen(const QHostAddress& address, const quint16 port) {
    if (m_server->isListening()) {
        return true;
    }
    if (!m_server->listen(address, port)) {
        return false;
    }
    m_heartbeat.start(m_limits.pingIntervalMs);
    return true;
}

void WebSocketServer::close() {
    m_heartbeat.stop();
    m_server->close();
    const auto ids = m_clients.keys();
    for (const quint64 id : ids) {
        auto it = m_clients.find(id);
        if (it == m_clients.end()) {
            continue;
        }
        QTcpSocket* socket = it->socket;
        const bool wasUpgraded = it->upgraded;
        if (wasUpgraded) {
            sendFrame(*it, kOpClose, QByteArray("\x03\xE9", 2) + "server shutdown");   // 1001
            socket->flush();
        }
        socket->disconnect(this);
        socket->abort();
        socket->deleteLater();
        m_clients.erase(it);
        if (wasUpgraded) {
            emit clientDisconnected(id);
        }
    }
}

bool WebSocketServer::isListening() const {
    return m_server->isListening();
}

quint16 WebSocketServer::serverPort() const {
    return m_server->serverPort();
}

QString WebSocketServer::errorString() const {
    return m_server->errorString();
}

void WebSocketServer::onNewConnection() {
    while (QTcpSocket* socket = m_server->nextPendingConnection()) {
        const QHostAddress peer = socket->peerAddress();
        if ((m_peerFilter && !m_peerFilter(peer)) || m_clients.size() >= m_limits.maxConnections) {
            qInfo().noquote() << "[Mobile] conexão recusada de" << peer.toString()
                              << (m_clients.size() >= m_limits.maxConnections ? "(limite de conexões)" : "(fora da rede local)");
            socket->abort();
            socket->deleteLater();
            continue;
        }
        socket->setSocketOption(QAbstractSocket::LowDelayOption, 1);
        const quint64 id = m_nextId++;
        Client client;
        client.socket = socket;
        client.lastSeen.start();
        m_clients.insert(id, client);

        connect(socket, &QTcpSocket::readyRead, this, [this, id]() { onReadyRead(id); });
        connect(socket, &QTcpSocket::disconnected, this, [this, id]() { onDisconnected(id); });
        QTimer::singleShot(m_limits.handshakeTimeoutMs, socket, [this, id]() {
            const auto it = m_clients.constFind(id);
            if (it != m_clients.constEnd() && !it->upgraded) {
                it->socket->abort();   // handshake não concluído a tempo
            }
        });
    }
}

void WebSocketServer::onReadyRead(const quint64 clientId) {
    auto it = m_clients.find(clientId);
    if (it == m_clients.end()) {
        return;
    }
    it->buffer.append(it->socket->readAll());
    it->lastSeen.restart();

    if (!it->upgraded) {
        if (!processHandshake(clientId, *it)) {
            return;
        }
        it = m_clients.find(clientId);
        if (it == m_clients.end()) {
            return;
        }
    }
    processFrames(clientId, *it);
}

bool WebSocketServer::processHandshake(const quint64 clientId, Client& client) {
    const int headerEnd = client.buffer.indexOf("\r\n\r\n");
    if (headerEnd < 0) {
        if (client.buffer.size() > m_limits.maxHeaderBytes) {
            client.socket->write(httpResponse("431 Request Header Fields Too Large"));
            client.socket->disconnectFromHost();
        }
        return false;
    }

    const QByteArray head = client.buffer.left(headerEnd);
    client.buffer.remove(0, headerEnd + 4);
    const QList<QByteArray> lines = head.split('\n');
    const QList<QByteArray> requestLine = lines.value(0).trimmed().split(' ');

    QHash<QByteArray, QByteArray> headers;
    for (int i = 1; i < lines.size(); ++i) {
        const int colon = lines[i].indexOf(':');
        if (colon > 0) {
            headers.insert(lines[i].left(colon).trimmed().toLower(), lines[i].mid(colon + 1).trimmed());
        }
    }

    QByteArray target = requestLine.value(1);
    if (const int q = target.indexOf('?'); q >= 0) {
        target.truncate(q);
    }
    QByteArray status;
    if (requestLine.size() < 3 || requestLine[0] != "GET") {
        status = "405 Method Not Allowed";
    } else if (target != m_path.toUtf8()) {
        status = "404 Not Found";
    } else if (headers.value("upgrade").toLower() != "websocket"
               || !headers.value("connection").toLower().contains("upgrade")
               || headers.value("sec-websocket-key").isEmpty()) {
        status = "426 Upgrade Required";
    } else if (headers.value("sec-websocket-version") != "13") {
        client.socket->write("HTTP/1.1 426 Upgrade Required\r\nSec-WebSocket-Version: 13\r\n"
                             "Content-Length: 0\r\nConnection: close\r\n\r\n");
        client.socket->disconnectFromHost();
        return false;
    }
    if (!status.isEmpty()) {
        client.socket->write(httpResponse(status));
        client.socket->disconnectFromHost();
        return false;
    }

    const QByteArray accept = QCryptographicHash::hash(headers.value("sec-websocket-key") + kWsGuid,
                                                       QCryptographicHash::Sha1).toBase64();
    QByteArray response = "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                          "Sec-WebSocket-Accept: " + accept + "\r\n";
    // Subprotocolo opcional "nyfm.v1": ecoado se o cliente pedir.
    for (const QByteArray& proto : headers.value("sec-websocket-protocol").split(',')) {
        if (proto.trimmed() == "nyfm.v1") {
            response += "Sec-WebSocket-Protocol: nyfm.v1\r\n";
            break;
        }
    }
    response += "\r\n";
    client.socket->write(response);
    client.upgraded = true;
    emit clientConnected(clientId);
    return true;
}

void WebSocketServer::processFrames(const quint64 clientId, Client& clientRef) {
    Client* client = &clientRef;
    while (!client->closing) {
        const QByteArray& buf = client->buffer;
        if (buf.size() < 2) {
            return;
        }
        const auto b0 = static_cast<quint8>(buf[0]);
        const auto b1 = static_cast<quint8>(buf[1]);
        const bool fin = (b0 & 0x80) != 0;
        const int opcode = b0 & 0x0F;
        const bool masked = (b1 & 0x80) != 0;
        quint64 length = b1 & 0x7F;
        int offset = 2;

        if ((b0 & 0x70) != 0 || !masked) {
            failConnection(clientId, 1002, "protocol error");   // RSV sem extensão / cliente sem máscara
            return;
        }
        if (length == 126) {
            if (buf.size() < 4) return;
            length = (static_cast<quint8>(buf[2]) << 8) | static_cast<quint8>(buf[3]);
            offset = 4;
        } else if (length == 127) {
            if (buf.size() < 10) return;
            length = 0;
            for (int i = 0; i < 8; ++i) {
                length = (length << 8) | static_cast<quint8>(buf[2 + i]);
            }
            offset = 10;
        }
        const bool control = (opcode & 0x8) != 0;
        if ((control && (!fin || length > 125))
            || length + static_cast<quint64>(client->fragments.size()) > static_cast<quint64>(m_limits.maxMessageBytes)) {
            failConnection(clientId, control ? 1002 : 1009, control ? "protocol error" : "message too big");
            return;
        }
        if (static_cast<quint64>(buf.size()) < offset + 4 + length) {
            return;   // frame incompleto
        }

        const QByteArray mask = buf.mid(offset, 4);
        QByteArray payload = buf.mid(offset + 4, static_cast<qsizetype>(length));
        for (qsizetype i = 0; i < payload.size(); ++i) {
            payload[i] = static_cast<char>(payload[i] ^ mask[i % 4]);
        }
        client->buffer.remove(0, offset + 4 + static_cast<qsizetype>(length));

        switch (opcode) {
        case kOpPing:
            sendFrame(*client, kOpPong, payload);
            break;
        case kOpPong:
            break;   // lastSeen já atualizado
        case kOpClose:
            client->closing = true;
            sendFrame(*client, kOpClose, payload.left(2));
            client->socket->disconnectFromHost();
            return;
        case kOpBinary:
            failConnection(clientId, 1003, "text only");
            return;
        case kOpText:
        case kOpContinuation: {
            if (opcode == kOpText) {
                if (client->fragmentOpcode != 0) {
                    failConnection(clientId, 1002, "protocol error");
                    return;
                }
                client->fragments = payload;
                client->fragmentOpcode = kOpText;
            } else {
                if (client->fragmentOpcode == 0) {
                    failConnection(clientId, 1002, "protocol error");
                    return;
                }
                client->fragments.append(payload);
            }
            if (fin) {
                const QByteArray message = client->fragments;
                client->fragments.clear();
                client->fragmentOpcode = 0;
                if (!isValidUtf8(message)) {
                    failConnection(clientId, 1007, "invalid utf-8");
                    return;
                }
                emit textMessageReceived(clientId, message);
                // O handler pode ter fechado/removido o cliente.
                const auto it = m_clients.find(clientId);
                if (it == m_clients.end()) {
                    return;
                }
                client = &*it;
            }
            break;
        }
        default:
            failConnection(clientId, 1002, "unknown opcode");
            return;
        }
    }
}

void WebSocketServer::sendFrame(Client& client, const int opcode, const QByteArray& payload) {
    QByteArray frame;
    frame.reserve(payload.size() + 10);
    frame.append(static_cast<char>(0x80 | opcode));
    const qsizetype n = payload.size();
    if (n < 126) {
        frame.append(static_cast<char>(n));
    } else if (n <= 0xFFFF) {
        frame.append(static_cast<char>(126));
        frame.append(static_cast<char>((n >> 8) & 0xFF));
        frame.append(static_cast<char>(n & 0xFF));
    } else {
        frame.append(static_cast<char>(127));
        for (int i = 7; i >= 0; --i) {
            frame.append(static_cast<char>((static_cast<quint64>(n) >> (8 * i)) & 0xFF));
        }
    }
    frame.append(payload);
    client.socket->write(frame);
}

bool WebSocketServer::sendText(const quint64 clientId, const QByteArray& utf8) {
    const auto it = m_clients.find(clientId);
    if (it == m_clients.end() || !it->upgraded || it->closing) {
        return false;
    }
    if (it->socket->bytesToWrite() > m_limits.maxPendingWriteBytes) {
        return false;   // cliente não está lendo: descarta em vez de acumular memória
    }
    sendFrame(*it, kOpText, utf8);
    // lastSeen só conta tráfego de ENTRADA (onReadyRead). Envio (snapshot,
    // ping JSON de keepalive, etc.) não deve impedir o corte de ociosos.
    return true;
}

void WebSocketServer::closeClient(const quint64 clientId, const quint16 code, const QByteArray& reason) {
    failConnection(clientId, code, reason);
}

void WebSocketServer::failConnection(const quint64 clientId, const quint16 code, const QByteArray& reason) {
    const auto it = m_clients.find(clientId);
    if (it == m_clients.end() || it->closing) {
        return;
    }
    it->closing = true;
    QByteArray payload;
    payload.append(static_cast<char>((code >> 8) & 0xFF));
    payload.append(static_cast<char>(code & 0xFF));
    payload.append(reason.left(120));
    sendFrame(*it, kOpClose, payload);
    QTcpSocket* socket = it->socket;
    socket->disconnectFromHost();
    QTimer::singleShot(2000, socket, [socket]() { socket->abort(); });
}

QHostAddress WebSocketServer::peerAddress(const quint64 clientId) const {
    const auto it = m_clients.constFind(clientId);
    return it == m_clients.constEnd() ? QHostAddress() : it->socket->peerAddress();
}

void WebSocketServer::onDisconnected(const quint64 clientId) {
    const auto it = m_clients.find(clientId);
    if (it == m_clients.end()) {
        return;
    }
    const bool wasUpgraded = it->upgraded;
    it->socket->deleteLater();
    m_clients.erase(it);
    if (wasUpgraded) {
        emit clientDisconnected(clientId);
    }
}

void WebSocketServer::onHeartbeat() {
    const auto ids = m_clients.keys();
    for (const quint64 id : ids) {
        const auto it = m_clients.find(id);
        if (it == m_clients.end() || !it->upgraded || it->closing) {
            continue;
        }
        if (it->lastSeen.elapsed() > m_limits.idleTimeoutMs) {
            qInfo().noquote() << "[Mobile] cliente sem resposta; desconectando" << it->socket->peerAddress().toString();
            it->socket->abort();
            continue;
        }
        // Não envia ping de controle RFC 6455 de forma proativa: clientes antigos
        // (ex.: Android 4.2 / HP 7.1) encerram a ligação ao receber um frame 0x9,
        // o que coincidia com o ciclo de ~15 s. A liveness vem do tráfego de
        // entrada do cliente (texto/binário, pong/close, inclusive pong RFC).
        // O keepalive da aplicação (JSON {type:ping} no MobileServer) provoca
        // uma resposta {type:pong}; o timeout de 45 s não é renovado por envio.
    }
}

} // namespace ny::ui::remote