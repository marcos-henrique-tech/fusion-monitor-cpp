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
#  include <sddl.h>
#  include <vector>
#  pragma comment(lib, "advapi32.lib")
#endif

namespace ny::ui::app {

#ifdef Q_OS_WIN
namespace {

    constexpr wchar_t kSessionMutex[] = L"Nyfari.NyFusionMonitor";
    constexpr wchar_t kLogonTask[] = L"\\Nyfari\\NyFusion Monitor";

    // DACL do usuário + SYSTEM + Administrators; rótulo obrigatório Medium
    // para um cliente médio conseguir conectar/abrir o objeto criado em High IL.
    PSECURITY_DESCRIPTOR makeUserMediumSd()
    {
        HANDLE token = nullptr;
        if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) {
            return nullptr;
        }
        DWORD needed = 0;
        GetTokenInformation(token, TokenUser, nullptr, 0, &needed);
        std::vector<unsigned char> buf(needed);
        if (needed == 0 || !GetTokenInformation(token, TokenUser, buf.data(), needed, &needed)) {
            CloseHandle(token);
            return nullptr;
        }
        CloseHandle(token);
        const auto* tu = reinterpret_cast<TOKEN_USER*>(buf.data());
        LPWSTR sidStr = nullptr;
        if (!ConvertSidToStringSidW(tu->User.Sid, &sidStr)) {
            return nullptr;
        }
        const std::wstring sddl = std::wstring(L"D:(A;;GA;;;") + sidStr
            + L")(A;;GA;;;BA)(A;;GA;;;SY)S:(ML;;NW;;;ME)";
        LocalFree(sidStr);
        PSECURITY_DESCRIPTOR sd = nullptr;
        if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(
                sddl.c_str(), SDDL_REVISION_1, &sd, nullptr)) {
            return nullptr;
        }
        return sd;
    }

    void applySdToHandle(HANDLE handle)
    {
        if (!handle || handle == INVALID_HANDLE_VALUE) {
            return;
        }
        PSECURITY_DESCRIPTOR sd = makeUserMediumSd();
        if (!sd) {
            return;
        }
        SetKernelObjectSecurity(handle, DACL_SECURITY_INFORMATION | LABEL_SECURITY_INFORMATION, sd);
        LocalFree(sd);
    }

} // namespace
#endif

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
    // Mutex de sessão para o instalador Inno (AppMutex=Nyfari.NyFusionMonitor).
    // SD com rótulo Medium: o instalador (médio) ainda detecta o app elevado.
    PSECURITY_DESCRIPTOR mutexSd = makeUserMediumSd();
    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.lpSecurityDescriptor = mutexSd;
    sa.bInheritHandle = FALSE;
    CreateMutexW(mutexSd ? &sa : nullptr, TRUE, kSessionMutex);
    if (mutexSd) {
        LocalFree(mutexSd);
    }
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
#ifdef Q_OS_WIN
    applyWindowsIpcSecurity();
#endif

    connect(m_server, &QLocalServer::newConnection, this, [this]() {
#ifdef Q_OS_WIN
        // Qt cria o próximo pipe depois do accept; reaplicar o rótulo Medium.
        applyWindowsIpcSecurity();
#endif
        while (QLocalSocket* socket = m_server->nextPendingConnection()) {
            connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
            connect(socket, &QLocalSocket::readyRead, this, [this, socket]() {
                if (!socket->canReadLine()) {
                    return;
                }
                const QString command = QString::fromUtf8(socket->readLine()).trimmed();
                handleClientCommand(socket, command);
            });
        }
    });
    return true;
}

void SingleInstance::handleClientCommand(QLocalSocket* socket, const QString& command)
{
    if (!m_handler) {
        m_pending.emplace_back(socket, command);
        return;
    }
    QByteArray reply;
    if (!command.isEmpty()) {
        reply = m_handler(command).toUtf8();
        if (!reply.isEmpty() && !reply.endsWith('\n')) {
            reply += '\n';
        }
    }
    socket->write(reply + "ok\n");
    socket->flush();
    socket->disconnectFromServer();
}

void SingleInstance::setCommandHandler(std::function<QString(const QString&)> handler)
{
    m_handler = std::move(handler);
    auto pending = std::move(m_pending);
    m_pending.clear();
    for (auto& item : pending) {
        if (item.first && item.first->state() == QLocalSocket::ConnectedState) {
            handleClientCommand(item.first, item.second);
        }
    }
}

#ifdef Q_OS_WIN
void SingleInstance::applyWindowsIpcSecurity()
{
    if (!m_server) {
        return;
    }
    const qintptr fd = m_server->socketDescriptor();
    if (fd != -1) {
        applySdToHandle(reinterpret_cast<HANDLE>(fd));
    }
}

bool SingleInstance::isProcessElevated()
{
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) {
        return false;
    }
    TOKEN_ELEVATION elev{};
    DWORD needed = 0;
    const BOOL ok = GetTokenInformation(token, TokenElevation, &elev, sizeof(elev), &needed);
    CloseHandle(token);
    return ok && elev.TokenIsElevated != 0;
}

QString SingleInstance::logonScheduledTaskName()
{
    return QString::fromWCharArray(kLogonTask);
}

bool SingleInstance::startLogonScheduledTask()
{
    std::wstring cmd = L"schtasks.exe /Run /TN \"";
    cmd += kLogonTask;
    cmd += L"\"";
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE,
            CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        qWarning().noquote() << "[App] schtasks /Run falhou:" << GetLastError();
        return false;
    }
    WaitForSingleObject(pi.hProcess, 15000);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    if (code != 0) {
        qInfo().noquote() << "[App] tarefa agendada não iniciou (schtasks código" << code << ")";
        return false;
    }
    return true;
}
#endif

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
