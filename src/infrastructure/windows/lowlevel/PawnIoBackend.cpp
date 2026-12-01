// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * @file PawnIoBackend.cpp
 * @author Marcos Henrique
 * @date 29/11/2026
 */
#include "PawnIoBackend.hpp"
#include "ny/log/Logger.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winioctl.h>
#include <intrin.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <mutex>
#include <sstream>
#include <unordered_set>

namespace ny::infra::windows::lowlevel {

    namespace math = ny::infra::common::cpu;

    namespace {
        // pawnio_um.h (PawnIO, GPL-2.0-or-later com exceção para módulos independentes via IOCTL)
        constexpr DWORD kPawnIoDeviceType = 41394;
        constexpr DWORD kIoctlPioLoadBinary = CTL_CODE(kPawnIoDeviceType, 0x821, METHOD_BUFFERED, FILE_ANY_ACCESS);
        constexpr DWORD kIoctlPioExecuteFn  = CTL_CODE(kPawnIoDeviceType, 0x841, METHOD_BUFFERED, FILE_ANY_ACCESS);
        constexpr std::size_t kFunctionNameLength = 32;
        constexpr wchar_t kDevicePath[] = L"\\\\?\\GLOBALROOT\\Device\\PawnIO";

        // Nuvoton (NCT6779D / NCT5532D e família NCT679x)
        constexpr std::uint8_t kNuvotonEnterKey = 0x87;
        constexpr std::uint8_t kNuvotonExitKey = 0xAA;
        constexpr std::uint8_t kSioLdnSelect = 0x07;
        constexpr std::uint8_t kSioChipId = 0x20;
        constexpr std::uint8_t kNuvotonHwmLdn = 0x0B;
        constexpr std::uint8_t kSioActivate = 0x30;
        constexpr std::uint8_t kSioBaseHigh = 0x60;
        constexpr std::uint8_t kHwmAddressOffset = 5;
        constexpr std::uint8_t kHwmDataOffset = 6;
        constexpr std::uint8_t kHwmBankSelect = 0x4E;

        struct FanChannel {
            std::uint16_t reg; ///< banco 4: byte alto em reg, baixo em reg+1
            const char* name;
            bool alwaysShow;
        };
        // NCT6779D (= NCT5532D, chip ID 0xC560) e NCT679x usam os mesmos registradores.
        // Ordem: fan da CPU primeiro.
        constexpr std::array<FanChannel, 5> kNuvotonFans{{
            { 0x4C2, "CPU Fan (CPUFANIN)", true },
            { 0x4C0, "System Fan (SYSFANIN)", true },
            { 0x4C4, "AUX Fan 0", false },
            { 0x4C6, "AUX Fan 1", false },
            { 0x4C8, "AUX Fan 2", false },
        }};

        const char* nuvotonName(std::uint16_t chipId) {
            switch (chipId >> 8) {
                case 0xC5: return "Nuvoton NCT6779D/NCT5532D";
                case 0xC8: return "Nuvoton NCT6791D";
                case 0xC9: return "Nuvoton NCT6792D";
                case 0xD1: return "Nuvoton NCT6793D";
                case 0xD3: return "Nuvoton NCT6795D";
                case 0xD4: return "Nuvoton NCT6796D/NCT6797D";
                case 0xD5: return "Nuvoton NCT6798D";
                case 0xD8: return "Nuvoton NCT6799D";
                default:   return nullptr;
            }
        }

        std::string hex(unsigned value, int width = 0) {
            char buf[16];
            std::snprintf(buf, sizeof(buf), "0x%0*X", width, value);
            return buf;
        }

        std::string pathUtf8(const std::filesystem::path& p) {
            const auto u8 = p.u8string();
            return std::string(reinterpret_cast<const char*>(u8.c_str()), u8.size());
        }

        std::filesystem::path executableDir() {
            std::wstring buffer(MAX_PATH, L'\0');
            for (;;) {
                const DWORD n = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
                if (n == 0) {
                    return {};
                }
                if (n < buffer.size()) {
                    buffer.resize(n);
                    break;
                }
                buffer.resize(buffer.size() * 2);
            }
            return std::filesystem::path(buffer).parent_path();
        }

        std::filesystem::path findModuleDir() {
            std::vector<std::filesystem::path> candidates;
            wchar_t env[MAX_PATH]{};
            if (GetEnvironmentVariableW(L"NY_PAWNIO_MODULES_DIR", env, MAX_PATH) > 0) {
                candidates.emplace_back(env);
            }
            const auto exeDir = executableDir();
            if (!exeDir.empty()) {
                candidates.push_back(exeDir / "pawnio");
                candidates.push_back(exeDir);
            }
            std::error_code ec;
            for (const auto& dir : candidates) {
                if (std::filesystem::exists(dir / "IntelMSR.bin", ec) || std::filesystem::exists(dir / "LpcIO.bin", ec)) {
                    return dir;
                }
            }
            return {};
        }

        std::optional<std::vector<std::uint8_t>> readFile(const std::filesystem::path& file) {
            std::ifstream in(file, std::ios::binary);
            if (!in) {
                return std::nullopt;
            }
            std::vector<std::uint8_t> data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            if (data.empty()) {
                return std::nullopt;
            }
            return data;
        }

        struct CpuId {
            bool intel{ false };
            unsigned family{ 0 };
            unsigned model{ 0 };
        };

        CpuId queryCpuId() {
            CpuId id;
            int regs[4]{};
            __cpuid(regs, 0);
            char vendor[13]{};
            std::memcpy(vendor + 0, &regs[1], 4);
            std::memcpy(vendor + 4, &regs[3], 4);
            std::memcpy(vendor + 8, &regs[2], 4);
            id.intel = std::strcmp(vendor, "GenuineIntel") == 0;

            __cpuid(regs, 1);
            const unsigned eax = static_cast<unsigned>(regs[0]);
            unsigned family = (eax >> 8) & 0xF;
            unsigned model = (eax >> 4) & 0xF;
            if (family == 0x6 || family == 0xF) {
                model |= ((eax >> 16) & 0xF) << 4;
            }
            if (family == 0xF) {
                family += (eax >> 20) & 0xFF;
            }
            id.family = family;
            id.model = model;
            return id;
        }

        /// Trava global do barramento ISA, compartilhada por LHM, HWiNFO, SIV etc.
        class IsaBusLock final {
        public:
            explicit IsaBusLock(void* mutex) : m_mutex(static_cast<HANDLE>(mutex)) {
                if (m_mutex) {
                    const DWORD r = WaitForSingleObject(m_mutex, 100);
                    m_locked = (r == WAIT_OBJECT_0 || r == WAIT_ABANDONED);
                }
            }
            ~IsaBusLock() {
                if (m_locked) {
                    ReleaseMutex(m_mutex);
                }
            }
            [[nodiscard]] bool locked() const { return m_locked; }

        private:
            HANDLE m_mutex{ nullptr };
            bool m_locked{ false };
        };
    } // namespace

    // ── PawnIoModule ────────────────────────────────────────────────────────

    PawnIoModule::~PawnIoModule() { close(); }

    unsigned long PawnIoModule::open() {
        close();
        HANDLE h = CreateFileW(kDevicePath, GENERIC_READ | GENERIC_WRITE,
            FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE) {
            return GetLastError();
        }
        m_handle = h;
        return ERROR_SUCCESS;
    }

    unsigned long PawnIoModule::load(const std::vector<std::uint8_t>& blob) {
        if (!isOpen()) {
            return ERROR_INVALID_HANDLE;
        }
        DWORD returned = 0;
        if (!DeviceIoControl(static_cast<HANDLE>(m_handle), kIoctlPioLoadBinary,
                const_cast<std::uint8_t*>(blob.data()), static_cast<DWORD>(blob.size()),
                nullptr, 0, &returned, nullptr)) {
            return GetLastError();
        }
        return ERROR_SUCCESS;
    }

    void PawnIoModule::close() {
        if (m_handle) {
            CloseHandle(static_cast<HANDLE>(m_handle));
            m_handle = nullptr;
        }
    }

    bool PawnIoModule::isOpen() const noexcept { return m_handle != nullptr; }

    std::optional<std::vector<std::uint64_t>> PawnIoModule::execute(const char* function,
                                                                     std::initializer_list<std::uint64_t> input,
                                                                     std::size_t outputCount) {
        if (!isOpen()) {
            return std::nullopt;
        }

        std::vector<std::uint8_t> in(kFunctionNameLength + input.size() * sizeof(std::uint64_t), 0);
        std::memcpy(in.data(), function, std::min(std::strlen(function), kFunctionNameLength - 1));
        std::size_t offset = kFunctionNameLength;
        for (const std::uint64_t v : input) {
            std::memcpy(in.data() + offset, &v, sizeof(v));
            offset += sizeof(v);
        }

        std::vector<std::uint64_t> out(outputCount, 0);
        DWORD returned = 0;
        if (!DeviceIoControl(static_cast<HANDLE>(m_handle), kIoctlPioExecuteFn,
                in.data(), static_cast<DWORD>(in.size()),
                out.empty() ? nullptr : out.data(), static_cast<DWORD>(out.size() * sizeof(std::uint64_t)),
                &returned, nullptr)) {
            const DWORD err = GetLastError();
            const char* name = (function && function[0]) ? function : "?";
            static std::mutex ioctlLogMutex;
            static std::unordered_set<std::string> loggedIoctlFails;
            bool firstFail = false;
            {
                std::lock_guard<std::mutex> lock(ioctlLogMutex);
                firstFail = loggedIoctlFails.insert(name).second;
            }
            if (firstFail) {
                ny::log::Logger::log(ny::log::Level::Warn, "PawnIO",
                    std::string("IOCTL_PIO_EXECUTE_FN ") + name
                    + " falhou, GetLastError=" + std::to_string(err)
                    + " (falhas seguintes desta função não serão repetidas no log)");
            }
            return std::nullopt;
        }
        out.resize(returned / sizeof(std::uint64_t));
        if (out.size() < outputCount) {
            return std::nullopt;
        }
        return out;
    }

    // ── PawnIoBackend ───────────────────────────────────────────────────────

    PawnIoBackend::PawnIoBackend() = default;

    PawnIoBackend::~PawnIoBackend() {
        if (m_isaMutex) {
            CloseHandle(static_cast<HANDLE>(m_isaMutex));
        }
    }

    std::string PawnIoBackend::installedVersion() {
        wchar_t value[64]{};
        DWORD size = sizeof(value);
        const LSTATUS st = RegGetValueW(HKEY_LOCAL_MACHINE,
            L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\PawnIO", L"DisplayVersion",
            RRF_RT_REG_SZ | RRF_SUBKEY_WOW6464KEY, nullptr, value, &size);
        if (st != ERROR_SUCCESS) {
            return {};
        }
        std::string out;
        for (const wchar_t* p = value; *p; ++p) {
            out.push_back(static_cast<char>(*p < 128 ? *p : '?'));
        }
        return out;
    }

    bool PawnIoBackend::probe() {
        m_msr.reset();
        m_lpc.reset();

        const std::string version = installedVersion();
        ny::log::Logger::log(ny::log::Level::Info, "PawnIO",
            "probe: versão instalada=" + (version.empty() ? std::string("(não registrada)") : version)
            + " device=\\\\?\\GLOBALROOT\\Device\\PawnIO");

        // 1) O device existe e podemos abri-lo?
        PawnIoModule test;
        const DWORD err = test.open();
        test.close();
        if (err != ERROR_SUCCESS) {
            ny::log::Logger::log(ny::log::Level::Warn, "PawnIO",
                "CreateFile(\\Device\\PawnIO) falhou, GetLastError=" + std::to_string(err)
                + (err == ERROR_ACCESS_DENIED ? " (ERROR_ACCESS_DENIED)" : ""));
            if (err == ERROR_ACCESS_DENIED) {
                m_status = "PawnIO " + (version.empty() ? std::string("instalado") : version)
                    + ", mas acesso negado: o app precisa rodar como administrador";
            } else if (version.empty()) {
                m_status = "PawnIO não instalado (driver \\Device\\PawnIO ausente)";
            } else {
                m_status = "PawnIO " + version + " registrado, mas o driver não está carregado (erro "
                    + std::to_string(err) + ")";
            }
            return false;
        }
        ny::log::Logger::log(ny::log::Level::Info, "PawnIO", "probe: device aberto com sucesso");

        // 2) Módulos
        const auto moduleDir = findModuleDir();
        if (moduleDir.empty()) {
            m_status = "PawnIO " + version + " acessível, mas IntelMSR.bin/LpcIO.bin não encontrados "
                       "(coloque-os em <exe>\\pawnio\\ ou defina NY_PAWNIO_MODULES_DIR)";
            ny::log::Logger::log(ny::log::Level::Warn, "PawnIO", m_status);
            return false;
        }
        ny::log::Logger::log(ny::log::Level::Info, "PawnIO", "módulos em " + pathUtf8(moduleDir));

        m_topology = CpuTopology::query();

        std::string msrNote;
        std::string sioNote;
        const bool msrOk = initMsr(moduleDir, msrNote);
        const bool sioOk = initSuperIo(moduleDir, sioNote);

        m_status = "PawnIO " + (version.empty() ? std::string("?") : version) + " | MSR: " + msrNote
            + " | Super I/O: " + sioNote;
        return msrOk || sioOk;
    }

    std::string PawnIoBackend::diagnose()
    {
        std::ostringstream out;
        auto line = [&](const std::string& s) {
            out << s << "\n";
            ny::log::Logger::log(ny::log::Level::Info, "PawnIO", s);
        };

        HANDLE token = nullptr;
        bool elevated = false;
        if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) {
            TOKEN_ELEVATION elev{};
            DWORD needed = 0;
            if (GetTokenInformation(token, TokenElevation, &elev, sizeof(elev), &needed)) {
                elevated = elev.TokenIsElevated != 0;
            }
            CloseHandle(token);
        }
        line(std::string("elevado=") + (elevated ? "sim" : "não"));
        line(std::string("PawnIO registrado=") + (installedVersion().empty() ? "(não)" : installedVersion()));

        const bool ok = probe();
        line(std::string("probe=") + (ok ? "ok" : "falhou"));
        line("status=" + m_status);

        const auto sample = read();
        if (!sample) {
            line("read()=vazio (sem temperatura, RAPL ou fans)");
        } else {
            if (sample->packageTemperatureCelsius) {
                line("pkgTempC=" + std::to_string(*sample->packageTemperatureCelsius));
            } else {
                line("pkgTempC=(indisponível)");
            }
            if (!sample->coreTemperaturesCelsius.empty()) {
                std::string cores;
                for (std::size_t i = 0; i < sample->coreTemperaturesCelsius.size(); ++i) {
                    if (i) cores += ", ";
                    cores += std::to_string(sample->coreTemperaturesCelsius[i]);
                }
                line("coreTempsC=[" + cores + "]");
            } else {
                line("coreTempsC=(vazio)");
            }
            if (sample->packagePowerWatts) {
                line("pkgPowerW=" + std::to_string(*sample->packagePowerWatts));
            }
        }
        return out.str();
    }

    bool PawnIoBackend::initMsr(const std::filesystem::path& moduleDir, std::string& note) {
        const CpuId cpu = queryCpuId();
        if (!cpu.intel) {
            note = "CPU não Intel (IntelMSR não se aplica)";
            return false;
        }
        const auto binPath = moduleDir / "IntelMSR.bin";
        const auto blob = readFile(binPath);
        if (!blob) {
            note = "IntelMSR.bin não encontrado";
            ny::log::Logger::log(ny::log::Level::Warn, "PawnIO",
                "IntelMSR.bin não encontrado em " + pathUtf8(binPath));
            return false;
        }
        ny::log::Logger::log(ny::log::Level::Info, "PawnIO",
            "carregando IntelMSR.bin (" + std::to_string(blob->size()) + " bytes) de " + pathUtf8(binPath));

        auto module = std::make_unique<PawnIoModule>();
        if (DWORD e = module->open(); e != ERROR_SUCCESS) {
            note = "falha ao abrir device (erro " + std::to_string(e) + ")";
            ny::log::Logger::log(ny::log::Level::Warn, "PawnIO", note);
            return false;
        }
        if (DWORD e = module->load(*blob); e != ERROR_SUCCESS) {
            note = "falha ao carregar IntelMSR.bin (erro " + std::to_string(e) + ")";
            ny::log::Logger::log(ny::log::Level::Warn, "PawnIO", note);
            return false;
        }
        ny::log::Logger::log(ny::log::Level::Info, "PawnIO",
            "IOCTL_PIO_LOAD_BINARY IntelMSR.bin ok");
        m_msr = std::move(module);

        if (m_topology.physicalCores.empty() || m_topology.packages.empty()) {
            note = "topologia de CPU indisponível";
            m_msr.reset();
            return false;
        }

        const auto& first = m_topology.packages.front();
        auto logMsr = [](const char* name, std::uint32_t addr, const std::optional<std::uint64_t>& value) {
            if (value) {
                char buf[48];
                std::snprintf(buf, sizeof(buf), "0x%llX", static_cast<unsigned long long>(*value));
                ny::log::Logger::log(ny::log::Level::Info, "PawnIO",
                    std::string("ioctl_read_msr(") + name + " " + hex(addr, 3) + ")=" + buf);
            } else {
                ny::log::Logger::log(ny::log::Level::Warn, "PawnIO",
                    std::string("ioctl_read_msr(") + name + " " + hex(addr, 3) + ") falhou");
            }
        };

        if (auto target = readMsr(first, math::kMsrTemperatureTarget)) {
            m_tjMax = math::tjMaxFromTemperatureTarget(*target);
            logMsr("IA32_TEMPERATURE_TARGET", 0x1A2, target);
            ny::log::Logger::log(ny::log::Level::Info, "PawnIO",
                "TjMax=" + std::to_string(m_tjMax) + " °C");
        } else {
            logMsr("IA32_TEMPERATURE_TARGET", 0x1A2, std::nullopt);
        }

        logMsr("IA32_THERM_STATUS", 0x19C, readMsr(first, math::kMsrIa32ThermStatus));
        logMsr("IA32_PACKAGE_THERM_STATUS", 0x1B1, readMsr(first, math::kMsrIa32PackageThermStatus));

        if (auto unit = readMsr(first, math::kMsrRaplPowerUnit)) {
            m_pkgEnergyUnit = math::raplEnergyUnitJoules(*unit);
            m_dramEnergyUnit = math::raplDramEnergyUnitJoules(*unit, cpu.family, cpu.model);
        } else {
            m_pkgEnergyUnit = 0.0; // sem RAPL
        }

        const double pkgWrap = m_pkgEnergyUnit * 4294967296.0;
        const double dramWrap = m_dramEnergyUnit * 4294967296.0;
        m_pkgMeters.assign(m_topology.packages.size(), math::EnergyRateMeter(pkgWrap));
        m_dramMeters.assign(m_topology.packages.size(), math::EnergyRateMeter(dramWrap));
        m_dramSupported = true;

        note = "ok (TjMax " + std::to_string(m_tjMax) + " °C, " + std::to_string(m_topology.physicalCores.size())
            + " núcleos, RAPL " + (m_pkgEnergyUnit > 0.0 ? "sim" : "não") + ")";
        ny::log::Logger::log(ny::log::Level::Info, "PawnIO", "IntelMSR: " + note);
        return true;
    }

    bool PawnIoBackend::initSuperIo(const std::filesystem::path& moduleDir, std::string& note) {
        const auto blob = readFile(moduleDir / "LpcIO.bin");
        if (!blob) {
            note = "LpcIO.bin não encontrado";
            return false;
        }

        auto module = std::make_unique<PawnIoModule>();
        if (DWORD e = module->open(); e != ERROR_SUCCESS) {
            note = "falha ao abrir device (erro " + std::to_string(e) + ")";
            return false;
        }
        if (DWORD e = module->load(*blob); e != ERROR_SUCCESS) {
            note = "falha ao carregar LpcIO.bin (erro " + std::to_string(e) + ")";
            return false;
        }

        if (!m_isaMutex) {
            m_isaMutex = CreateMutexW(nullptr, FALSE, L"Global\\Access_ISABUS.HTP.Method");
        }
        IsaBusLock lock(m_isaMutex);
        if (!lock.locked()) {
            note = "não foi possível obter a trava do barramento ISA";
            return false;
        }

        constexpr std::array<std::pair<std::uint64_t, std::uint16_t>, 2> slots{{ { 0, 0x2E }, { 1, 0x4E } }};
        for (const auto& [slot, port] : slots) {
            if (!module->execute("ioctl_select_slot", { slot }, 0)) {
                continue;
            }
            // Entrar no modo de configuração (Nuvoton/Winbond: 0x87, 0x87)
            module->execute("ioctl_pio_outb", { port, kNuvotonEnterKey }, 0);
            module->execute("ioctl_pio_outb", { port, kNuvotonEnterKey }, 0);

            const auto hi = module->execute("ioctl_superio_inb", { kSioChipId }, 1);
            const auto lo = module->execute("ioctl_superio_inb", { kSioChipId + 1u }, 1);
            const std::uint16_t chipId = (hi && lo)
                ? static_cast<std::uint16_t>(((hi->front() & 0xFF) << 8) | (lo->front() & 0xFF)) : 0;

            const char* chipName = nuvotonName(chipId);
            if (!chipName) {
                module->execute("ioctl_pio_outb", { port, kNuvotonExitKey }, 0);
                if (chipId != 0 && chipId != 0xFFFF) {
                    note = "chip " + hex(chipId, 4) + " em " + hex(port) + " não suportado";
                }
                continue;
            }

            module->execute("ioctl_find_bars", {}, 0);
            module->execute("ioctl_superio_outb", { kSioLdnSelect, kNuvotonHwmLdn }, 0);
            const auto active = module->execute("ioctl_superio_inb", { kSioActivate }, 1);
            const auto baseHi = module->execute("ioctl_superio_inb", { kSioBaseHigh }, 1);
            const auto baseLo = module->execute("ioctl_superio_inb", { kSioBaseHigh + 1u }, 1);
            module->execute("ioctl_pio_outb", { port, kNuvotonExitKey }, 0);

            std::uint16_t base = (baseHi && baseLo)
                ? static_cast<std::uint16_t>((((baseHi->front() & 0xFF) << 8) | (baseLo->front() & 0xFF)) & 0xFFF8) : 0;

            if (base == 0 || base == 0xFFF8) {
                note = std::string(chipName) + " (" + hex(chipId, 4) + ") sem endereço do monitor de hardware";
                return false;
            }
            if (active && (active->front() & 0x01) == 0) {
                note = std::string(chipName) + ": monitor de hardware desativado pela BIOS";
                return false;
            }

            m_chipId = chipId;
            m_hwmBase = base;
            m_lpc = std::move(module);
            note = std::string(chipName) + " (" + hex(chipId, 4) + ") em " + hex(base);
            return true;
        }

        if (note.empty()) {
            note = "nenhum Super I/O Nuvoton encontrado em 0x2E/0x4E";
        }
        return false;
    }

    std::optional<std::uint64_t> PawnIoBackend::readMsr(const LogicalCpuRef& cpu, std::uint32_t msr) {
        if (!m_msr) {
            return std::nullopt;
        }
        ScopedThreadAffinity affinity(cpu);
        if (!affinity.ok()) {
            return std::nullopt;
        }
        auto out = m_msr->execute("ioctl_read_msr", { msr }, 1);
        if (!out) {
            return std::nullopt;
        }
        return out->front();
    }

    void PawnIoBackend::readTemperatures(CpuLowLevelSample& sample) {
        if (!m_msr) {
            return;
        }
        for (const auto& core : m_topology.physicalCores) {
            const auto raw = readMsr(core, math::kMsrIa32ThermStatus);
            const auto t = raw ? math::temperatureFromThermStatus(*raw, m_tjMax, true) : std::nullopt;
            if (!t) {
                sample.coreTemperaturesCelsius.clear();
                break;
            }
            sample.coreTemperaturesCelsius.push_back(*t);
        }

        std::optional<double> hottest;
        for (const auto& pkg : m_topology.packages) {
            if (const auto raw = readMsr(pkg, math::kMsrIa32PackageThermStatus)) {
                if (const auto t = math::temperatureFromThermStatus(*raw, m_tjMax, false)) {
                    hottest = hottest ? std::max(*hottest, *t) : *t;
                }
            }
        }
        sample.packageTemperatureCelsius = hottest;
    }

    void PawnIoBackend::readRapl(CpuLowLevelSample& sample) {
        if (!m_msr || m_pkgEnergyUnit <= 0.0) {
            return;
        }
        double pkgTotal = 0.0;
        double dramTotal = 0.0;
        bool pkgAny = false;
        bool dramAny = false;

        for (std::size_t i = 0; i < m_topology.packages.size(); ++i) {
            const auto& pkg = m_topology.packages[i];
            if (const auto raw = readMsr(pkg, math::kMsrPkgEnergyStatus)) {
                const double joules = static_cast<double>(*raw & 0xFFFFFFFFull) * m_pkgEnergyUnit;
                if (const auto w = m_pkgMeters[i].update(joules)) {
                    pkgTotal += *w;
                    pkgAny = true;
                }
            }
            if (m_dramSupported) {
                if (const auto raw = readMsr(pkg, math::kMsrDramEnergyStatus)) {
                    const double joules = static_cast<double>(*raw & 0xFFFFFFFFull) * m_dramEnergyUnit;
                    if (const auto w = m_dramMeters[i].update(joules)) {
                        dramTotal += *w;
                        dramAny = true;
                    }
                } else {
                    m_dramSupported = false; // MSR fora da whitelist ou inexistente
                }
            }
        }

        if (pkgAny) sample.packagePowerWatts = pkgTotal;
        if (dramAny) sample.dramPowerWatts = dramTotal;
    }

    std::optional<std::uint8_t> PawnIoBackend::hwmRead(std::uint16_t bankedRegister) {
        const std::uint64_t address = m_hwmBase + kHwmAddressOffset;
        const std::uint64_t data = m_hwmBase + kHwmDataOffset;
        const std::uint64_t bank = bankedRegister >> 8;
        const std::uint64_t index = bankedRegister & 0xFF;

        if (!m_lpc->execute("ioctl_pio_outb", { address, kHwmBankSelect }, 0)) return std::nullopt;
        if (!m_lpc->execute("ioctl_pio_outb", { data, bank }, 0)) return std::nullopt;
        if (!m_lpc->execute("ioctl_pio_outb", { address, index }, 0)) return std::nullopt;
        const auto value = m_lpc->execute("ioctl_pio_inb", { data }, 1);
        if (!value) return std::nullopt;
        return static_cast<std::uint8_t>(value->front() & 0xFF);
    }

    void PawnIoBackend::readFans(CpuLowLevelSample& sample) {
        if (!m_lpc || m_hwmBase == 0) {
            return;
        }
        IsaBusLock lock(m_isaMutex);
        if (!lock.locked()) {
            return;
        }
        for (const auto& fan : kNuvotonFans) {
            const auto hi = hwmRead(fan.reg);
            const auto lo = hwmRead(static_cast<std::uint16_t>(fan.reg + 1));
            if (!hi || !lo) {
                continue;
            }
            const std::uint32_t rpm = (static_cast<std::uint32_t>(*hi) << 8) | *lo;
            if (rpm >= 0xFFFF || rpm > 20000) {
                continue; // leitura inválida
            }
            if (rpm == 0 && !fan.alwaysShow) {
                continue;
            }
            sample.fans.push_back({ fan.name, rpm });
        }
    }

    std::optional<CpuLowLevelSample> PawnIoBackend::read() {
        CpuLowLevelSample sample;
        readTemperatures(sample);
        readRapl(sample);
        readFans(sample);

        if (!sample.hasTemperature() && !sample.packagePowerWatts && sample.fans.empty()) {
            // A primeira leitura de RAPL só arma o contador; considere vivo se o MSR respondeu.
            if (m_msr && !m_topology.packages.empty()
                && readMsr(m_topology.packages.front(), math::kMsrTemperatureTarget)) {
                return sample;
            }
            m_status = "PawnIO deixou de responder";
            return std::nullopt;
        }
        return sample;
    }

} // namespace ny::infra::windows::lowlevel
