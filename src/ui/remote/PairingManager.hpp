#pragma once
/**
 * @file PairingManager.hpp
 * @author Marcos Henrique
 * @date 30/11/2026
 * @brief Pareamento e credenciais dos dispositivos móveis.
 *
 * - Janela de pareamento: só aceita PIN/código enquanto está aberta (o usuário abre
 *   na tela "Conectar celular", na bandeja ou com --pair). Dura 5 min, fecha após um
 *   pareamento bem-sucedido e após 5 tentativas erradas (anti força bruta).
 * - PIN de 6 dígitos (digitação manual) e código de uso único de 128 bits (QR).
 *   Ambos são gerados com QRandomGenerator::system() a cada abertura da janela.
 * - Cada dispositivo pareado recebe um token de 256 bits; só o SHA-256 é gravado.
 *   O token expira se ficar 90 dias sem uso; pode ser revogado a qualquer momento.
 * - Armazenamento: QSettings("Nyfari", "NyFusionMonitor"), grupo "mobile". Para
 *   testes, NY_MOBILE_SETTINGS_INI=<arquivo.ini> usa um INI em vez do registro.
 */
#ifndef NY_FUSION_MONITOR_PAIRING_MANAGER_HPP
#define NY_FUSION_MONITOR_PAIRING_MANAGER_HPP

#include <memory>
#include <optional>

#include <QDateTime>
#include <QList>
#include <QObject>
#include <QString>
#include <QTimer>

class QSettings;

namespace ny::ui::remote {

class PairingManager final : public QObject {
    Q_OBJECT

public:
    static constexpr int kWindowSeconds = 300;
    static constexpr int kMaxFailedAttempts = 5;
    static constexpr int kTokenIdleExpiryDays = 90;

    enum class Result {
        Ok,
        WindowClosed,   ///< pareamento não está aberto no desktop
        Invalid,        ///< PIN/código errado
        LockedOut,      ///< tentativas esgotadas: janela fechada
    };

    struct Device final {
        QString   id;
        QString   name;
        QDateTime pairedAt;
        QDateTime lastSeen;
    };

    struct Issued final {
        QString deviceId;
        QString token;
    };

    explicit PairingManager(QObject* parent = nullptr);
    ~PairingManager() override;

    /// Identificador estável deste desktop (UUID gerado na primeira execução).
    [[nodiscard]] QString serverId() const { return m_serverId; }

    // ── Janela de pareamento ─────────────────────────────────────────────────
    void openWindow(int seconds = kWindowSeconds);   ///< gera PIN/código novos
    void closeWindow();
    [[nodiscard]] bool isWindowOpen() const { return m_windowOpen; }
    [[nodiscard]] QDateTime windowExpiresAt() const { return m_expiresAt; }
    [[nodiscard]] QString pin() const { return m_windowOpen ? m_pin : QString(); }
    [[nodiscard]] QString pairCode() const { return m_windowOpen ? m_code : QString(); }

    [[nodiscard]] Result verifyPin(const QString& pin);
    [[nodiscard]] Result verifyCode(const QString& code);

    // ── Dispositivos ─────────────────────────────────────────────────────────
    /// Registra um dispositivo (após verify* == Ok) e fecha a janela de pareamento.
    [[nodiscard]] Issued registerDevice(const QString& deviceName);
    /// Nome do dispositivo se o token confere (e não expirou); atualiza "visto por último".
    [[nodiscard]] std::optional<QString> verifyToken(const QString& deviceId, const QString& token);
    [[nodiscard]] QList<Device> devices() const;
    bool revoke(const QString& deviceId);
    void revokeAll();

signals:
    void windowChanged();
    void devicesChanged();
    void deviceRevoked(const QString& deviceId);
    void devicePaired(const QString& deviceId, const QString& deviceName);

public:
    /// QSettings do recurso mobile (registro, ou o INI de NY_MOBILE_SETTINGS_INI).
    [[nodiscard]] static std::unique_ptr<QSettings> openSettings();

private:
    [[nodiscard]] Result verifySecret(const QString& candidate, const QString& expected);

    QString   m_serverId;
    bool      m_windowOpen{false};
    QString   m_pin;
    QString   m_code;
    QDateTime m_expiresAt;
    int       m_failedAttempts{0};
    QTimer    m_expiryTimer;
};

} // namespace ny::ui::remote

#endif // NY_FUSION_MONITOR_PAIRING_MANAGER_HPP