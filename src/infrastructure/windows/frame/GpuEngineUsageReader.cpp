/**
 * @file GpuEngineUsageReader.cpp
 * @author Marcos Henrique
 * @date 30/11/2026
 */
#include "windows/frame/GpuEngineUsageReader.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#  define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#  define NOMINMAX
#endif
#include <windows.h>
#include <pdh.h>
#include <pdhmsg.h>

#include <algorithm>
#include <cstdio>
#include <cwchar>
#include <cwctype>
#include <vector>

namespace ny::infra::windows::frame {

namespace {

bool startsWithI(const wchar_t* s, const wchar_t* prefix)
{
    return _wcsnicmp(s, prefix, std::wcslen(prefix)) == 0;
}

// "pid_1234_luid_..." → 1234; 0 se não casar.
std::uint32_t parsePid(const wchar_t* name)
{
    if (!startsWithI(name, L"pid_")) return 0;
    std::uint32_t pid = 0;
    for (const wchar_t* p = name + 4; *p && std::iswdigit(*p); ++p) {
        pid = pid * 10 + static_cast<std::uint32_t>(*p - L'0');
    }
    return pid;
}

} // namespace

GpuEngineUsageReader::GpuEngineUsageReader()
{
    PDH_HQUERY query = nullptr;
    if (PdhOpenQueryW(nullptr, 0, &query) != ERROR_SUCCESS) {
        m_error = "PdhOpenQuery falhou";
        return;
    }
    PDH_HCOUNTER counter = nullptr;
    const PDH_STATUS st = PdhAddEnglishCounterW(query, L"\\GPU Engine(*)\\Utilization Percentage", 0, &counter);
    if (st != ERROR_SUCCESS) {
        PdhCloseQuery(query);
        m_error = "contador \"GPU Engine\" indisponível (status 0x" + [st] {
            char buf[16];
            std::snprintf(buf, sizeof(buf), "%08lX", static_cast<unsigned long>(st));
            return std::string(buf);
        }() + ")";
        return;
    }
    m_query   = query;
    m_counter = counter;
}

GpuEngineUsageReader::~GpuEngineUsageReader()
{
    if (m_query) PdhCloseQuery(static_cast<PDH_HQUERY>(m_query));
}

bool GpuEngineUsageReader::isRenderEngineType(const wchar_t* t)
{
    if (!t) return false;
    if (startsWithI(t, L"High Priority ")) t += 14;
    return _wcsicmp(t, L"3D") == 0 || startsWithI(t, L"Compute") || startsWithI(t, L"Graphics");
}

bool GpuEngineUsageReader::read(std::unordered_map<std::uint32_t, double>& out)
{
    out.clear();
    if (!m_query) return false;
    if (PdhCollectQueryData(static_cast<PDH_HQUERY>(m_query)) != ERROR_SUCCESS) return false;
    if (!m_primed) {   // contador de taxa: a 1ª coleta só serve de base
        m_primed = true;
        return false;
    }

    std::vector<unsigned char> buffer;
    DWORD bytes = 0, count = 0;
    PDH_STATUS st = PDH_MORE_DATA;
    for (int attempt = 0; attempt < 3 && st == PDH_MORE_DATA; ++attempt) {
        bytes = static_cast<DWORD>(buffer.size());
        count = 0;
        st = PdhGetFormattedCounterArrayW(static_cast<PDH_HCOUNTER>(m_counter),
                                          PDH_FMT_DOUBLE | PDH_FMT_NOCAP100, &bytes, &count,
                                          buffer.empty() ? nullptr
                                                         : reinterpret_cast<PPDH_FMT_COUNTERVALUE_ITEM_W>(buffer.data()));
        if (st == PDH_MORE_DATA) buffer.resize(static_cast<size_t>(bytes) + 4096);
    }
    if (st != ERROR_SUCCESS) return false;

    const auto* items = reinterpret_cast<const PDH_FMT_COUNTERVALUE_ITEM_W*>(buffer.data());
    for (DWORD i = 0; i < count; ++i) {
        const auto& it = items[i];
        if (!it.szName) continue;
        if (it.FmtValue.CStatus != PDH_CSTATUS_VALID_DATA && it.FmtValue.CStatus != PDH_CSTATUS_NEW_DATA) continue;
        const std::uint32_t pid = parsePid(it.szName);
        if (pid == 0) continue;
        const wchar_t* eng = std::wcsstr(it.szName, L"engtype_");
        if (!eng || !isRenderEngineType(eng + 8)) continue;
        const double v = it.FmtValue.doubleValue;
        if (v > 0.0) out[pid] += v;
    }
    for (auto& [pid, v] : out) v = std::min(v, 100.0);
    return true;
}

} // namespace ny::infra::windows::frame
