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

#ifdef Q_OS_WIN
#  include <qt_windows.h>
#endif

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

#ifdef Q_OS_WIN
    // Mutex de sessão para o instalador Inno (AppMutex=Nyfari.NyFusionMonitor)
    // detectar a instância em execução. O SO libera o handle no término do processo.
    CreateMutexW(nullptr, TRUE, L"Nyfari.NyFusionMonitor");
#endif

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
                // Resposta: texto opcional do handler e, por último, a linha "ok".
                QByteArray reply;
                if (!command.isEmpty() && m_handler) {
                    reply = m_handler(command).toUtf8();
                    if (!reply.isEmpty() && !reply.endsWith('\n')) {
                        reply += '\n';
                    }
                }
                socket->write(reply + "ok\n");
                socket->flush();
                socket->disconnectFromServer();
                if (!command.isEmpty() && !m_handler) {
                    emit commandReceived(command);
                }
            });
        }
    });
    return true;
}

bool SingleInstance::sendToPrimary(const QString& command, const int timeoutMs, QString* reply) {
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
    // Lê até a instância principal fechar a conexão (a resposta pode ter várias linhas).
    QByteArray data;
    while (socket.state() == QLocalSocket::ConnectedState && !deadline.hasExpired()) {
        if (socket.waitForReadyRead(static_cast<int>(qMax<qint64>(50, deadline.remainingTime())))) {
            data += socket.readAll();
        }
    }
    data += socket.readAll();
    socket.abort();

    QByteArray body = data;
    while (body.endsWith('\n') || body.endsWith('\r')) {
        body.chop(1);
    }
    const qsizetype lastBreak = body.lastIndexOf('\n');
    const QByteArray lastLine = (lastBreak < 0 ? body : body.mid(lastBreak + 1)).trimmed();
    if (reply) {
        *reply = lastBreak < 0 ? QString() : QString::fromUtf8(body.left(lastBreak));
    }
    return lastLine == "ok";
}

} // namespace ny::ui::app