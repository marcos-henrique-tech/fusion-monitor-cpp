#pragma once
/**
 * @file ServiceAdvertiser.hpp
 * @author Marcos Henrique
 * @date 30/11/2026
 * @brief Anúncio DNS-SD/mDNS do servidor mobile ("_nyfusion._tcp.local").
 *
 * - Windows (10 1809+): API nativa DnsServiceRegister/DnsServiceDeRegister (dnsapi),
 *   respondida pelo próprio serviço de DNS do Windows — sem biblioteca extra e sem
 *   socket multicast nosso.
 * - macOS: dns_sd.h (Bonjour / DNSServiceRegister), já presente no sistema.
 * - Linux: ainda não implementado (planejado: Avahi via D-Bus). start() retorna
 *   false e o app segue com QR/IP manual.
 */
#ifndef NY_FUSION_MONITOR_SERVICE_ADVERTISER_HPP
#define NY_FUSION_MONITOR_SERVICE_ADVERTISER_HPP

#include <memory>

#include <QList>
#include <QPair>
#include <QString>

namespace ny::ui::remote {

class ServiceAdvertiser final {
public:
    static constexpr const char* kServiceType = "_nyfusion._tcp";

    ServiceAdvertiser();
    ~ServiceAdvertiser();

    ServiceAdvertiser(const ServiceAdvertiser&) = delete;
    ServiceAdvertiser& operator=(const ServiceAdvertiser&) = delete;

    /// Anuncia "<instanceName>._nyfusion._tcp.local" na porta dada, com os TXT records.
    bool start(const QString& instanceName, quint16 port, const QList<QPair<QString, QString>>& txt);
    void stop();

    [[nodiscard]] bool isActive() const;
    /// Texto curto para a UI/log ("anunciado", "falhou: …", "indisponível nesta plataforma").
    [[nodiscard]] QString status() const;

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

} // namespace ny::ui::remote

#endif // NY_FUSION_MONITOR_SERVICE_ADVERTISER_HPP