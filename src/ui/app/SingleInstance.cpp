/**
 * @file SingleInstance.cpp
 * @author Marcos Henrique
 * @date 29/11/2026
 */
#include "SingleInstance.hpp"

#include <QCryptographicHash>
#include <QDeadlineTimer>
#include <QDebug>
#include <QDir>
#include <QLocalServer>
#include <QLocalSocket>
#include <QLockFile>
#include <QThread>

namespace ny::ui::app {

SingleInstance::SingleInstance(QObject* parent)
    : QObject(parent) {}

SingleInstance::~SingleInstance() {
    if (m_server) {
        m_server->close();
    }
    if (m_lock) {
        m_lock->unlock();
    }
}

QString SingleInstance::userKey() {
    QString user = qEnvironmentVariable("USERNAME");
    if (user.isEmpty()) {
        user = qEnvironmentVariable("USER");
    }
    const QByteArray hash = QCryptographicHash::hash(user.toUtf8(), QCryptographicHash::Sha1).toHex();
    return QString::fromLatin1(hash.left(12));
}

QString SingleInstance::serverName() {
    return QStringLiteral("NyFusionMonitor-%1").arg(userKey());
}

QString SingleInstance::lockFilePath() {
    return QDir::temp().filePath(QStringLiteral("nyfusionmonitor-%1.lock").arg(userKey()));
}

bool SingleInstance::tryBecomePrimary() {
    m_lock = std::make_unique<QLockFile>(lockFilePath());
    m_lock->setStaleLockTime(0);   // obsoleta só se o PID dono não existir mais
    if (!m_lock->tryLock(0)) {
        m_lock.reset();
        return false;
    }

    m_server = new QLocalServer(this);
    m_server->setSocketOptions(QLocalServer::UserAccessOption);
    if (!m_server->listen(serverName())) {
        // Linux: socket órfão de uma execução que caiu; a trava já é nossa, então limpa.
        QLocalServer::removeServer(serverName());
        if (!m_server->listen(serverName())) {
            qWarning().noquote() << "[App] canal de instância única indisponível:" << m_server->errorString();
        }
    }

    connect(m_server, &QLocalServer::newConnection, this, [this]() {
        while (QLocalSocket* socket = m_server->nextPendingConnection()) {
            connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
            connect(socket, &QLocalSocket::readyRead, this, [this, socket]() {
                if (!socket->canReadLine()) {
                    return;
                }
                const QString command = QString::fromUtf8(socket->readLine()).trimmed();
                socket->write("ok\n");
                socket->flush();
                socket->disconnectFromServer();
                if (!command.isEmpty()) {
                    emit commandReceived(command);
                }
            });
        }
    });
    return true;
}

bool SingleInstance::sendToPrimary(const QString& command, const int timeoutMs) {
    const QDeadlineTimer deadline(timeoutMs);
    QLocalSocket socket;
    // A instância principal pode estar inicializando: tenta até o prazo.
    while (true) {
        socket.connectToServer(serverName());
        if (socket.waitForConnected(250)) {
            break;
        }
        socket.abort();
        if (deadline.hasExpired()) {
            return false;
        }
        QThread::msleep(100);
    }

    socket.write(command.toUtf8() + '\n');
    if (!socket.waitForBytesWritten(static_cast<int>(qMax<qint64>(250, deadline.remainingTime())))) {
        return false;
    }
    const bool confirmed = socket.waitForReadyRead(static_cast<int>(qMax<qint64>(250, deadline.remainingTime())))
        && socket.readLine().trimmed() == "ok";
    socket.disconnectFromServer();
    return confirmed;
}

} // namespace ny::ui::app