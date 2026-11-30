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
 */
#ifndef NY_FUSION_MONITOR_SINGLE_INSTANCE_HPP
#define NY_FUSION_MONITOR_SINGLE_INSTANCE_HPP

#include <memory>

#include <QObject>
#include <QString>

class QLocalServer;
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
    [[nodiscard]] static bool sendToPrimary(const QString& command, int timeoutMs = 5000);

signals:
    void commandReceived(const QString& command);

private:
    [[nodiscard]] static QString userKey();
    [[nodiscard]] static QString serverName();
    [[nodiscard]] static QString lockFilePath();

    std::unique_ptr<QLockFile> m_lock;
    QLocalServer* m_server{nullptr};
};

} // namespace ny::ui::app

#endif // NY_FUSION_MONITOR_SINGLE_INSTANCE_HPP