#pragma once
/**
 * @file MobilePairingDialog.hpp
 * @author Marcos Henrique
 * @date 30/11/2026
 * @brief Tela "Conectar celular": liga/desliga o servidor LAN, mostra QR/PIN/URLs e
 *        lista os dispositivos pareados.
 *
 * Enquanto a tela está visível, a janela de pareamento fica aberta (PIN e código do
 * QR válidos por 5 min, uso único). Fechar a tela fecha o pareamento; dispositivos
 * já pareados continuam conectando pelo token.
 */
#ifndef NY_FUSION_MONITOR_MOBILE_PAIRING_DIALOG_HPP
#define NY_FUSION_MONITOR_MOBILE_PAIRING_DIALOG_HPP

#include <QDialog>
#include <QTimer>

class QCheckBox;
class QLabel;
class QListWidget;
class QPushButton;

namespace ny::ui::remote {
class MobileServer;
}

namespace ny::ui::qt {

class MobilePairingDialog final : public QDialog {
    Q_OBJECT

public:
    explicit MobilePairingDialog(ny::ui::remote::MobileServer& server, QWidget* parent = nullptr);

protected:
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;

private:
    void refreshServer();
    void refreshPairing();
    void refreshDevices();
    void updateCountdown();

    ny::ui::remote::MobileServer& m_server;
    QCheckBox*   m_enabled{nullptr};
    QLabel*      m_status{nullptr};
    QLabel*      m_discovery{nullptr};
    QLabel*      m_urls{nullptr};
    QLabel*      m_qr{nullptr};
    QLabel*      m_pin{nullptr};
    QLabel*      m_expiry{nullptr};
    QPushButton* m_newCode{nullptr};
    QListWidget* m_devices{nullptr};
    QPushButton* m_remove{nullptr};
    QPushButton* m_removeAll{nullptr};
    QTimer       m_countdown;
};

} // namespace ny::ui::qt

#endif // NY_FUSION_MONITOR_MOBILE_PAIRING_DIALOG_HPP