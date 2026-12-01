#pragma once
/**
 * @file SingleInstance.hpp
 * @author Marcos Henrique
 * @date 29/11/2026
 * @brief Garante uma única instância por usuário e encaminha comandos para ela.
 *
 * - Trava: QLockFile em <temp>/nyfusionmonitor-<usuário>.lock. É liberada pelo SO se o
 *   processo morrer e o Qt remove a trava de um PID que não existe mais.
 * - Canal: QLocalServer (named pipe no Windows, socket local no Linux), acessível só
 *   pelo próprio usuário. Uma segunda execução envia "show", "background" ou "quit" e
 *   encerra sem abrir outra sessão ETW.
 * - Windows: mutex de sessão "Nyfari.NyFusionMonitor" (Inno Setup AppMutex). A DACL e
 *   o rótulo obrigatório (Medium) permitem que um cliente médio fale com um servidor
 *   elevado (e o contrário), no mesmo usuário. Tarefa agendada:
 *   "\Nyfari\NyFusion Monitor".
 */
#ifndef NY_FUSION_MONITOR_SINGLE_INSTANCE_HPP
#define NY_FUSION_MONITOR_SINGLE_INSTANCE_HPP

#include <functional>
#include <memory>
#include <utility>
#include <vector>

#include <QObject>
#include <QString>

class QLocalServer;
class QLocalSocket;
class QLockFile;

namespace ny::ui::app {

class SingleInstance final : public QObject {
    Q_OBJECT

public:
    explicit SingleInstance(QObject* parent = nullptr);
    ~SingleInstance() override;

    /// true = este processo é a instância principal (trava adquirida e canal aberto).
    [[nodiscard]] bool tryBecomePrimary();

    /// Envia um comando à instância principal. Retorna true se ela confirmou.
    /// Se @p reply não for nulo, recebe o texto que a instância devolveu (ex.: "pair").
    [[nodiscard]] static bool sendToPrimary(const QString& command, int timeoutMs = 5000,
                                            QString* reply = nullptr);

    /// Trata comandos com resposta: o texto devolvido vai para quem enviou, antes do "ok".
    /// Comandos que chegarem antes do handler ficam na fila.
    void setCommandHandler(std::function<QString(const QString&)> handler);

#ifdef Q_OS_WIN
    /// true se este processo tem TokenElevation (executando como administrador).
    [[nodiscard]] static bool isProcessElevated();
    /// Nome da tarefa de logon criada pelo instalador all-users (`schtasks /TN`).
    [[nodiscard]] static QString logonScheduledTaskName();
    /// Dispara a tarefa (\Nyfari\NyFusion Monitor) sem UAC. false se ela não existe.
    [[nodiscard]] static bool startLogonScheduledTask();
#endif

signals:
    void commandReceived(const QString& command);

private:
    [[nodiscard]] static QString userKey();
    [[nodiscard]] static QString serverName();
    [[nodiscard]] static QString lockFilePath();

    void handleClientCommand(QLocalSocket* socket, const QString& command);
#ifdef Q_OS_WIN
    void applyWindowsIpcSecurity();
#endif

    std::function<QString(const QString&)> m_handler;
    std::unique_ptr<QLockFile> m_lock;
    QLocalServer* m_server{nullptr};
    std::vector<std::pair<QLocalSocket*, QString>> m_pending;
};

} // namespace ny::ui::app

#endif // NY_FUSION_MONITOR_SINGLE_INSTANCE_HPP
