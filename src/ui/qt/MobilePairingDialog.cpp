/**
 * @file MobilePairingDialog.cpp
 * @author Marcos Henrique
 * @date 30/11/2026
 */
#include "MobilePairingDialog.hpp"

#include <QCheckBox>
#include <QDateTime>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPixmap>
#include <QPushButton>
#include <QVBoxLayout>

#include "remote/MobileServer.hpp"
#include "remote/PairingManager.hpp"
#include "remote/PairingQr.hpp"

namespace ny::ui::qt {

namespace {
constexpr int kQrPixels = 200;
}

MobilePairingDialog::MobilePairingDialog(ny::ui::remote::MobileServer& server, QWidget* parent)
    : QDialog(parent)
    , m_server(server)
{
    setWindowTitle(QStringLiteral("Conectar celular — NyFusion Monitor"));
    setModal(false);
    setMinimumWidth(600);

    auto* root = new QVBoxLayout(this);

    // ── Servidor ─────────────────────────────────────────────────────────────
    auto* serverBox = new QGroupBox(QStringLiteral("Servidor na rede local"), this);
    auto* serverLayout = new QVBoxLayout(serverBox);
    m_enabled = new QCheckBox(QStringLiteral("Permitir conexão do app mobile (Wi-Fi/rede local)"), serverBox);
    m_status = new QLabel(serverBox);
    m_status->setWordWrap(true);
    m_discovery = new QLabel(serverBox);
    m_discovery->setWordWrap(true);
    m_urls = new QLabel(serverBox);
    m_urls->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_urls->setWordWrap(true);
    serverLayout->addWidget(m_enabled);
    serverLayout->addWidget(m_status);
    serverLayout->addWidget(m_discovery);
    serverLayout->addWidget(m_urls);
    root->addWidget(serverBox);

    // ── Pareamento ───────────────────────────────────────────────────────────
    auto* pairBox = new QGroupBox(QStringLiteral("Parear um novo dispositivo"), this);
    auto* pairLayout = new QHBoxLayout(pairBox);
    m_qr = new QLabel(pairBox);
    m_qr->setFixedSize(kQrPixels, kQrPixels);
    m_qr->setAlignment(Qt::AlignCenter);
    m_qr->setStyleSheet(QStringLiteral("background:#ffffff; color:#333333; border-radius:8px;"));
    pairLayout->addWidget(m_qr);
    auto* pinColumn = new QVBoxLayout();
    auto* howTo = new QLabel(QStringLiteral("No app: escaneie o QR code ou digite o PIN abaixo."), pairBox);
    howTo->setWordWrap(true);
    m_pin = new QLabel(pairBox);
    m_pin->setTextInteractionFlags(Qt::TextSelectableByMouse);
    QFont pinFont = m_pin->font();
    pinFont.setPointSize(26);
    pinFont.setBold(true);
    pinFont.setLetterSpacing(QFont::AbsoluteSpacing, 4);
    m_pin->setFont(pinFont);
    m_expiry = new QLabel(pairBox);
    m_newCode = new QPushButton(QStringLiteral("Gerar novo código"), pairBox);
    m_newCode->setObjectName(QStringLiteral("overlayPrimaryBtn"));
    pinColumn->addWidget(howTo);
    pinColumn->addSpacing(8);
    pinColumn->addWidget(m_pin);
    pinColumn->addWidget(m_expiry);
    pinColumn->addStretch();
    pinColumn->addWidget(m_newCode);
    pairLayout->addLayout(pinColumn, 1);
    root->addWidget(pairBox);

    // ── Dispositivos ─────────────────────────────────────────────────────────
    auto* devBox = new QGroupBox(QStringLiteral("Dispositivos pareados"), this);
    auto* devLayout = new QVBoxLayout(devBox);
    m_devices = new QListWidget(devBox);
    m_devices->setMinimumHeight(56);
    m_devices->setMaximumHeight(96);
    auto* devButtons = new QVBoxLayout();
    m_remove = new QPushButton(QStringLiteral("Remover"), devBox);
    m_removeAll = new QPushButton(QStringLiteral("Remover todos"), devBox);
    devButtons->addWidget(m_remove);
    devButtons->addWidget(m_removeAll);
    devButtons->addStretch();
    auto* devRow = new QHBoxLayout();
    devRow->addWidget(m_devices, 1);
    devRow->addLayout(devButtons);
    devLayout->addLayout(devRow);
    root->addWidget(devBox);

    auto* firewall = new QLabel(
        QStringLiteral("Só rede local (sem internet, sem UPnP). Se o Firewall do Windows perguntar, "
                       "permita apenas em <b>Redes privadas</b>; o app não cria regras sozinho."),
        this);
    firewall->setWordWrap(true);
    firewall->setTextFormat(Qt::RichText);
    QFont small = firewall->font();
    small.setPointSizeF(small.pointSizeF() * 0.9);
    firewall->setFont(small);

    auto* close = new QPushButton(QStringLiteral("Fechar"), this);
    close->setObjectName(QStringLiteral("overlaySecondaryBtn"));
    connect(close, &QPushButton::clicked, this, &QDialog::close);
    auto* bottom = new QHBoxLayout();
    bottom->addWidget(firewall, 1);
    bottom->addSpacing(12);
    bottom->addWidget(close, 0, Qt::AlignBottom);
    root->addLayout(bottom);

    // ── Sinais ───────────────────────────────────────────────────────────────
    connect(m_enabled, &QCheckBox::toggled, this, [this](const bool on) {
        if (on != m_server.isEnabled()) {
            m_server.setEnabled(on);
        }
        if (on && isVisible() && m_server.isRunning() && !m_server.pairing().isWindowOpen()) {
            m_server.pairing().openWindow();
        }
    });
    connect(m_newCode, &QPushButton::clicked, this, [this]() {
        if (m_server.isRunning()) {
            m_server.pairing().openWindow();
        }
    });
    connect(m_remove, &QPushButton::clicked, this, [this]() {
        if (QListWidgetItem* item = m_devices->currentItem()) {
            m_server.pairing().revoke(item->data(Qt::UserRole).toString());
        }
    });
    connect(m_removeAll, &QPushButton::clicked, this, [this]() {
        if (QMessageBox::question(this, windowTitle(),
                                  QStringLiteral("Remover todos os dispositivos pareados? Eles precisarão parear de novo."))
            == QMessageBox::Yes) {
            m_server.pairing().revokeAll();
        }
    });
    connect(&m_server, &ny::ui::remote::MobileServer::stateChanged, this, &MobilePairingDialog::refreshServer);
    connect(&m_server, &ny::ui::remote::MobileServer::clientsChanged, this, &MobilePairingDialog::refreshDevices);
    connect(&m_server.pairing(), &ny::ui::remote::PairingManager::windowChanged, this, &MobilePairingDialog::refreshPairing);
    connect(&m_server.pairing(), &ny::ui::remote::PairingManager::devicesChanged, this, &MobilePairingDialog::refreshDevices);
    m_countdown.setInterval(1000);
    connect(&m_countdown, &QTimer::timeout, this, &MobilePairingDialog::updateCountdown);

    refreshServer();
}

void MobilePairingDialog::showEvent(QShowEvent* event) {
    QDialog::showEvent(event);
    if (m_server.isRunning() && !m_server.pairing().isWindowOpen()) {
        m_server.pairing().openWindow();
    }
    m_countdown.start();
    refreshServer();
}

void MobilePairingDialog::hideEvent(QHideEvent* event) {
    QDialog::hideEvent(event);
    m_countdown.stop();
    m_server.pairing().closeWindow();   // sem tela aberta, ninguém novo pareia
}

void MobilePairingDialog::refreshServer() {
    const QSignalBlocker block(m_enabled);
    m_enabled->setChecked(m_server.isEnabled() && !m_server.isDisabledByCli());
    m_enabled->setEnabled(!m_server.isDisabledByCli());
    m_status->setText(m_server.statusText());
    m_discovery->setText(QStringLiteral("Descoberta automática (mDNS): ") + m_server.discoveryStatus());
    const QStringList urls = m_server.urls();
    m_urls->setText(urls.isEmpty() ? QString()
                                   : QStringLiteral("Conexão manual: ") + urls.join(QStringLiteral("  ·  ")));
    refreshPairing();
    refreshDevices();
}

void MobilePairingDialog::refreshPairing() {
    const bool open = m_server.isRunning() && m_server.pairing().isWindowOpen();
    m_newCode->setEnabled(m_server.isRunning());
    if (!open) {
        m_qr->setPixmap(QPixmap());
        m_qr->setText(m_server.isRunning() ? QStringLiteral("Pareamento fechado.\nClique em \"Gerar novo código\".")
                                           : QStringLiteral("Servidor desligado."));
        m_pin->setText(QStringLiteral("— — —"));
        m_expiry->clear();
        return;
    }
    const QImage img = ny::ui::remote::qr::toImage(m_server.pairingQrPayload());
    if (img.isNull()) {
        m_qr->setText(QStringLiteral("QR indisponível — use o PIN"));
    } else {
        // Escala inteira (pixels nítidos) que caiba no quadro.
        const int scale = qMax(1, kQrPixels / img.width());
        m_qr->setPixmap(QPixmap::fromImage(img.scaled(img.width() * scale, img.height() * scale)));
    }
    const QString pin = m_server.pairing().pin();
    m_pin->setText(pin.left(3) + QLatin1Char(' ') + pin.mid(3));
    updateCountdown();
}

void MobilePairingDialog::updateCountdown() {
    if (!m_server.pairing().isWindowOpen()) {
        m_expiry->clear();
        return;
    }
    const qint64 secs = qMax<qint64>(0, QDateTime::currentDateTimeUtc().secsTo(m_server.pairing().windowExpiresAt()));
    m_expiry->setText(QStringLiteral("Expira em %1:%2 · uso único")
                          .arg(secs / 60).arg(secs % 60, 2, 10, QLatin1Char('0')));
}

void MobilePairingDialog::refreshDevices() {
    const QString selected = m_devices->currentItem() ? m_devices->currentItem()->data(Qt::UserRole).toString() : QString();
    m_devices->clear();
    const auto connected = m_server.connectedClients();
    for (const auto& d : m_server.pairing().devices()) {
        bool online = false;
        for (const auto& c : connected) {
            online = online || c.deviceId == d.id;
        }
        const QString when = d.lastSeen.isValid() ? d.lastSeen.toLocalTime().toString(QStringLiteral("dd/MM/yyyy HH:mm")) : QString();
        auto* item = new QListWidgetItem(
            QStringLiteral("%1  ·  %2").arg(d.name, online ? QStringLiteral("conectado") : QStringLiteral("visto em ") + when),
            m_devices);
        item->setData(Qt::UserRole, d.id);
        if (d.id == selected) {
            m_devices->setCurrentItem(item);
        }
    }
    m_remove->setEnabled(m_devices->count() > 0);
    m_removeAll->setEnabled(m_devices->count() > 0);
}

} // namespace ny::ui::qt