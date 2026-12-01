// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * @file PdhThermalZoneReader.cpp
 * @author Marcos Henrique
 * @date 01/12/2026
 */
#include "PdhThermalZoneReader.hpp"

#include "ny/log/Logger.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cwchar>
#include <string>
#include <vector>

#include <windows.h>
#include <pdh.h>
#include <pdhmsg.h>

#pragma comment(lib, "pdh.lib")

namespace ny::infra::windows::reader {

    namespace {

        constexpr double kMinCelsius = 1.0;
        constexpr double kMaxCelsius = 115.0;

        std::optional<double> toCelsius(double raw, bool highPrecisionTenthsKelvin)
        {
            double celsius = 0.0;
            if (highPrecisionTenthsKelvin) {
                celsius = (raw / 10.0) - 273.15;
            } else if (raw > 1000.0) {
                celsius = (raw / 10.0) - 273.15;
            } else if (raw > 200.0) {
                celsius = raw - 273.15;
            } else {
                celsius = raw;
            }
            if (celsius >= kMinCelsius && celsius <= kMaxCelsius && std::isfinite(celsius)) {
                return celsius;
            }
            return std::nullopt;
        }

        std::string narrow(const wchar_t* ws)
        {
            if (ws == nullptr || ws[0] == L'\0') {
                return {};
            }
            const int bytes = WideCharToMultiByte(CP_UTF8, 0, ws, -1, nullptr, 0, nullptr, nullptr);
            if (bytes <= 1) {
                return {};
            }
            std::string out(static_cast<std::size_t>(bytes - 1), '\0');
            WideCharToMultiByte(CP_UTF8, 0, ws, -1, out.data(), bytes, nullptr, nullptr);
            return out;
        }

        std::optional<DWORD> englishNameIndex(const std::wstring& name)
        {
            HKEY key = nullptr;
            if (RegOpenKeyExW(
                    HKEY_LOCAL_MACHINE,
                    L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Perflib\\009",
                    0,
                    KEY_READ | KEY_WOW64_64KEY,
                    &key) != ERROR_SUCCESS) {
                return std::nullopt;
            }
            DWORD type = 0;
            DWORD size = 0;
            if (RegQueryValueExW(key, L"Counter", nullptr, &type, nullptr, &size) != ERROR_SUCCESS
                || size == 0) {
                RegCloseKey(key);
                return std::nullopt;
            }
            std::vector<wchar_t> buf(size / sizeof(wchar_t) + 2, L'\0');
            const DWORD querySize = size;
            if (RegQueryValueExW(
                    key, L"Counter", nullptr, &type,
                    reinterpret_cast<LPBYTE>(buf.data()), &size) != ERROR_SUCCESS) {
                RegCloseKey(key);
                return std::nullopt;
            }
            RegCloseKey(key);
            (void)querySize;

            const wchar_t* p = buf.data();
            const wchar_t* const end = buf.data() + buf.size();
            while (p < end && *p != L'\0') {
                const std::wstring id(p);
                p += id.size() + 1;
                if (p >= end || *p == L'\0') {
                    break;
                }
                const std::wstring n(p);
                p += n.size() + 1;
                if (_wcsicmp(n.c_str(), name.c_str()) == 0) {
                    return static_cast<DWORD>(_wtoi(id.c_str()));
                }
            }
            return std::nullopt;
        }

        std::wstring localizedPerfName(DWORD index)
        {
            DWORD chars = 0;
            PdhLookupPerfNameByIndexW(nullptr, index, nullptr, &chars);
            if (chars == 0) {
                return {};
            }
            std::wstring name(chars, L'\0');
            if (PdhLookupPerfNameByIndexW(nullptr, index, name.data(), &chars) != ERROR_SUCCESS) {
                return {};
            }
            if (const auto z = name.find(L'\0'); z != std::wstring::npos) {
                name.resize(z);
            }
            return name;
        }

        // Converte um caminho inglês (\Object(*)\Counter) para o idioma do Windows.
        std::wstring localizeCounterPath(const wchar_t* englishPath)
        {
            const std::wstring path(englishPath);
            if (path.size() < 3 || path[0] != L'\\') {
                return {};
            }
            const auto objEnd = path.find_first_of(L"\\(", 1);
            if (objEnd == std::wstring::npos) {
                return {};
            }
            const std::wstring object = path.substr(1, objEnd - 1);
            std::wstring instance;
            std::size_t counterStart = 0;
            if (path[objEnd] == L'(') {
                const auto close = path.find(L')', objEnd);
                if (close == std::wstring::npos || close + 1 >= path.size() || path[close + 1] != L'\\') {
                    return {};
                }
                instance = path.substr(objEnd + 1, close - objEnd - 1);
                counterStart = close + 2;
            } else {
                counterStart = objEnd + 1;
            }
            const std::wstring counter = path.substr(counterStart);
            const auto objIdx = englishNameIndex(object);
            const auto ctrIdx = englishNameIndex(counter);
            if (!objIdx || !ctrIdx) {
                return {};
            }
            const auto objLoc = localizedPerfName(*objIdx);
            const auto ctrLoc = localizedPerfName(*ctrIdx);
            if (objLoc.empty() || ctrLoc.empty()) {
                return {};
            }
            std::wstring out = L"\\" + objLoc;
            if (path[objEnd] == L'(') {
                out += L"(" + instance + L")";
            }
            out += L"\\" + ctrLoc;
            return out;
        }

        PDH_STATUS addThermalCounter(PDH_HQUERY query, const wchar_t* englishPath, PDH_HCOUNTER* out)
        {
            *out = nullptr;
            PDH_STATUS status = PdhAddEnglishCounterW(query, englishPath, 0, out);
            if (status == ERROR_SUCCESS) {
                return status;
            }
            const std::wstring localized = localizeCounterPath(englishPath);
            if (localized.empty()) {
                return status;
            }
            PDH_HCOUNTER localizedCounter = nullptr;
            const PDH_STATUS locStatus = PdhAddCounterW(query, localized.c_str(), 0, &localizedCounter);
            if (locStatus == ERROR_SUCCESS) {
                *out = localizedCounter;
                return locStatus;
            }
            return status;
        }

        bool collectArray(PDH_HCOUNTER counter, bool highPrecision,
                          std::optional<PdhThermalZoneReader::Reading>& best)
        {
            if (counter == nullptr) {
                return false;
            }
            DWORD bufferSize = 0;
            DWORD itemCount = 0;
            PDH_STATUS status = PdhGetFormattedCounterArrayW(
                counter, PDH_FMT_DOUBLE | PDH_FMT_NOCAP100, &bufferSize, &itemCount, nullptr);
            if (status != PDH_MORE_DATA || bufferSize == 0) {
                return false;
            }
            std::vector<std::byte> buffer(bufferSize);
            auto* items = reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(buffer.data());
            status = PdhGetFormattedCounterArrayW(
                counter, PDH_FMT_DOUBLE | PDH_FMT_NOCAP100, &bufferSize, &itemCount, items);
            if (status != ERROR_SUCCESS) {
                return false;
            }
            bool any = false;
            for (DWORD i = 0; i < itemCount; ++i) {
                const auto cstatus = items[i].FmtValue.CStatus;
                if (cstatus != PDH_CSTATUS_VALID_DATA && cstatus != PDH_CSTATUS_NEW_DATA) {
                    continue;
                }
                const auto celsius = toCelsius(items[i].FmtValue.doubleValue, highPrecision);
                if (!celsius) {
                    continue;
                }
                any = true;
                if (!best || *celsius > best->celsius) {
                    best = PdhThermalZoneReader::Reading{ *celsius, narrow(items[i].szName) };
                }
            }
            return any;
        }

    } // namespace

    PdhThermalZoneReader::PdhThermalZoneReader()
    {
        PDH_HQUERY query = nullptr;
        const PDH_STATUS openStatus = PdhOpenQueryW(nullptr, 0, &query);
        if (openStatus != ERROR_SUCCESS) {
            using ny::log::Logger;
            Logger::log(ny::log::Level::Info, "PdhThermalZoneReader",
                "PdhOpenQuery falhou: " + std::to_string(static_cast<long>(openStatus)));
            return;
        }

        PDH_HCOUNTER highPrecision = nullptr;
        PDH_HCOUNTER temperature = nullptr;
        const PDH_STATUS hp = addThermalCounter(
            query,
            L"\\Thermal Zone Information(*)\\High Precision Temperature",
            &highPrecision);
        const PDH_STATUS temp = addThermalCounter(
            query,
            L"\\Thermal Zone Information(*)\\Temperature",
            &temperature);
        if (hp != ERROR_SUCCESS && temp != ERROR_SUCCESS) {
            using ny::log::Logger;
            Logger::log(ny::log::Level::Info, "PdhThermalZoneReader",
                "Contadores de zona térmica ACPI indisponíveis (PDH hp="
                + std::to_string(static_cast<long>(hp))
                + " temp=" + std::to_string(static_cast<long>(temp)) + ")");
            PdhCloseQuery(query);
            return;
        }

        PdhCollectQueryData(query);
        m_query = query;
        m_highPrecision = (hp == ERROR_SUCCESS) ? highPrecision : nullptr;
        m_temperature = (temp == ERROR_SUCCESS) ? temperature : nullptr;
        m_available = true;
        using ny::log::Logger;
        Logger::log(ny::log::Level::Info, "PdhThermalZoneReader",
            std::string("Contadores de zona térmica ACPI prontos (hp=")
            + (m_highPrecision ? "ok" : "nao")
            + ", temp=" + (m_temperature ? "ok" : "nao") + ")");
    }

    PdhThermalZoneReader::~PdhThermalZoneReader()
    {
        if (m_query != nullptr) {
            PdhCloseQuery(static_cast<PDH_HQUERY>(m_query));
        }
    }

    std::optional<PdhThermalZoneReader::Reading> PdhThermalZoneReader::read()
    {
        if (!m_available || m_query == nullptr) {
            return std::nullopt;
        }
        const PDH_STATUS collect = PdhCollectQueryData(static_cast<PDH_HQUERY>(m_query));
        if (collect != ERROR_SUCCESS) {
            if (!m_loggedEmpty) {
                using ny::log::Logger;
                if (collect == PDH_NO_DATA) {
                    Logger::log(ny::log::Level::Info, "PdhThermalZoneReader",
                        "Nenhuma instância de zona térmica ACPI no PDH (comum em desktops/workstations)");
                } else {
                    Logger::log(ny::log::Level::Info, "PdhThermalZoneReader",
                        "PdhCollectQueryData falhou: " + std::to_string(static_cast<long>(collect)));
                }
                m_loggedEmpty = true;
            }
            return std::nullopt;
        }

        std::optional<Reading> best;
        collectArray(static_cast<PDH_HCOUNTER>(m_highPrecision), true, best);
        if (!best) {
            collectArray(static_cast<PDH_HCOUNTER>(m_temperature), false, best);
        }

        using ny::log::Logger;
        if (!best) {
            if (!m_loggedEmpty) {
                Logger::log(ny::log::Level::Info, "PdhThermalZoneReader",
                    "Nenhuma instância de zona térmica ACPI no PDH (comum em desktops/workstations)");
                m_loggedEmpty = true;
            }
            return std::nullopt;
        }

        if (!m_loggedValue) {
            Logger::log(ny::log::Level::Info, "PdhThermalZoneReader",
                "Zona térmica ACPI (aproximada): " + std::to_string(best->celsius) + " C"
                + (best->instance.empty() ? std::string() : (" [" + best->instance + "]")));
            m_loggedValue = true;
        }
        return best;
    }

} // namespace ny::infra::windows::reader
