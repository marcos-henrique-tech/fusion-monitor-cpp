/**
 * @file ServiceAdvertiser.cpp
 * @author Marcos Henrique
 * @date 30/11/2026
 */
#include "ServiceAdvertiser.hpp"

#include <QDebug>

#if defined(Q_OS_WIN)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <windns.h>

#include <atomic>
#include <vector>
#endif

namespace ny::ui::remote {

#if defined(Q_OS_WIN)

namespace {

/// Estado compartilhado com o callback do dnsapi (roda numa thread do sistema).
struct Registration final {
    DNS_SERVICE_REGISTER_REQUEST request{};
    PDNS_SERVICE_INSTANCE instance{nullptr};
    HANDLE done{nullptr};
    std::atomic<DWORD> status{DNS_REQUEST_PENDING};
};

VOID WINAPI onRegisterComplete(DWORD status, PVOID context, PDNS_SERVICE_INSTANCE instance) {
    auto* reg = static_cast<Registration*>(context);
    if (instance) {
        DnsServiceFreeInstance(instance);
    }
    reg->status.store(status);
    SetEvent(reg->done);
}

} // namespace

struct ServiceAdvertiser::Impl final {
    Registration* reg{nullptr};
    QString lastStatus{QStringLiteral("inativo")};
};

ServiceAdvertiser::ServiceAdvertiser() : m_impl(std::make_unique<Impl>()) {}

ServiceAdvertiser::~ServiceAdvertiser() {
    stop();
}

bool ServiceAdvertiser::start(const QString& instanceName, const quint16 port,
                              const QList<QPair<QString, QString>>& txt) {
    stop();

    wchar_t host[256]{};
    DWORD hostLen = 256;
    if (!GetComputerNameExW(ComputerNameDnsHostname, host, &hostLen)) {
        m_impl->lastStatus = QStringLiteral("falhou: nome do computador indisponível");
        return false;
    }
    const std::wstring fullName = (instanceName + QStringLiteral(".") + QString::fromLatin1(kServiceType)
                                   + QStringLiteral(".local")).toStdWString();
    const std::wstring hostName = std::wstring(host) + L".local";

    std::vector<std::wstring> keys;
    std::vector<std::wstring> values;
    for (const auto& [k, v] : txt) {
        keys.push_back(k.toStdWString());
        values.push_back(v.toStdWString());
    }
    std::vector<PCWSTR> keyPtrs;
    std::vector<PCWSTR> valuePtrs;
    for (size_t i = 0; i < keys.size(); ++i) {
        keyPtrs.push_back(keys[i].c_str());
        valuePtrs.push_back(values[i].c_str());
    }

    auto* reg = new Registration();
    reg->instance = DnsServiceConstructInstance(fullName.c_str(), hostName.c_str(), nullptr, nullptr, port, 0, 0,
                                                static_cast<DWORD>(keyPtrs.size()),
                                                keyPtrs.empty() ? nullptr : keyPtrs.data(),
                                                valuePtrs.empty() ? nullptr : valuePtrs.data());
    if (!reg->instance) {
        delete reg;
        m_impl->lastStatus = QStringLiteral("falhou: DnsServiceConstructInstance");
        return false;
    }
    reg->done = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    reg->request.Version = DNS_QUERY_REQUEST_VERSION1;
    reg->request.InterfaceIndex = 0;   // todas as interfaces
    reg->request.pServiceInstance = reg->instance;
    reg->request.pRegisterCompletionCallback = onRegisterComplete;
    reg->request.pQueryContext = reg;
    reg->request.unicastEnabled = FALSE;

    const DWORD rc = DnsServiceRegister(&reg->request, nullptr);
    if (rc != DNS_REQUEST_PENDING) {
        DnsServiceFreeInstance(reg->instance);
        CloseHandle(reg->done);
        delete reg;
        m_impl->lastStatus = QStringLiteral("falhou: DnsServiceRegister (%1)").arg(rc);
        qWarning().noquote() << "[Mobile] mDNS:" << m_impl->lastStatus;
        return false;
    }
    // A conclusão chega pelo callback; espera brevemente para informar o status.
    WaitForSingleObject(reg->done, 1500);
    const DWORD status = reg->status.load();
    m_impl->reg = reg;
    if (status == ERROR_SUCCESS) {
        m_impl->lastStatus = QStringLiteral("anunciado");
    } else if (status == DNS_REQUEST_PENDING) {
        m_impl->lastStatus = QStringLiteral("anunciando");
    } else {
        m_impl->lastStatus = QStringLiteral("falhou (%1)").arg(status);
    }
    qInfo().noquote() << "[Mobile] mDNS" << QString::fromStdWString(fullName) << "porta" << port << "->" << m_impl->lastStatus;
    return status == ERROR_SUCCESS || status == DNS_REQUEST_PENDING;
}

void ServiceAdvertiser::stop() {
    Registration* reg = m_impl->reg;
    if (!reg) {
        return;
    }
    m_impl->reg = nullptr;
    ResetEvent(reg->done);
    const DWORD rc = DnsServiceDeRegister(&reg->request, nullptr);
    const bool completed = rc != DNS_REQUEST_PENDING || WaitForSingleObject(reg->done, 2000) == WAIT_OBJECT_0;
    DnsServiceFreeInstance(reg->instance);
    if (completed) {
        CloseHandle(reg->done);
        delete reg;   // callback já rodou: seguro liberar
    }
    // Se o callback não veio em 2 s, o bloco fica vazado de propósito (ele ainda pode rodar).
    m_impl->lastStatus = QStringLiteral("inativo");
    qInfo().noquote() << "[Mobile] mDNS: anúncio removido";
}

bool ServiceAdvertiser::isActive() const {
    return m_impl->reg != nullptr;
}

QString ServiceAdvertiser::status() const {
    return m_impl->lastStatus;
}

#else   // ── Linux/macOS: ainda sem anúncio (ver docs/mobile-protocol.md) ───────────

struct ServiceAdvertiser::Impl final {};

ServiceAdvertiser::ServiceAdvertiser() : m_impl(std::make_unique<Impl>()) {}
ServiceAdvertiser::~ServiceAdvertiser() = default;

bool ServiceAdvertiser::start(const QString&, quint16, const QList<QPair<QString, QString>>&) {
    qInfo().noquote() << "[Mobile] mDNS não implementado nesta plataforma; use QR ou IP manual";
    return false;
}

void ServiceAdvertiser::stop() {}

bool ServiceAdvertiser::isActive() const {
    return false;
}

QString ServiceAdvertiser::status() const {
    return QStringLiteral("indisponível nesta plataforma (use QR/IP)");
}

#endif

} // namespace ny::ui::remote