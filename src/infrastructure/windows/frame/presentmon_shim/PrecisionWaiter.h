// SPDX-License-Identifier: GPL-3.0-or-later
// Fusion Monitor — shim mínimo para compilar o PresentData (Intel PresentMon, MIT)
// sem a CommonUtilities completa (que puxa PresentMonAPI/serviço). Copiado pelo
// CMake para _deps/presentmon/<sha>/IntelPresentMon/CommonUtilities/.
#pragma once
#ifndef NY_PRESENTMON_SHIM_PRECISIONWAITER_H
#define NY_PRESENTMON_SHIM_PRECISIONWAITER_H
#include <cstdint>
#include <windows.h>

namespace pmon::util {

inline int64_t GetCurrentTimestamp() noexcept
{
    LARGE_INTEGER t{};
    QueryPerformanceCounter(&t);
    return t.QuadPart;
}

inline double GetTimestampPeriodSeconds() noexcept
{
    LARGE_INTEGER f{};
    QueryPerformanceFrequency(&f);
    return f.QuadPart > 0 ? 1.0 / static_cast<double>(f.QuadPart) : 0.0;
}

inline double TimestampDeltaToSeconds(int64_t start, int64_t end, double period) noexcept
{
    return static_cast<double>(end - start) * period;
}

// Usado apenas no pacing de playback de ETL; em sessão realtime não é chamado.
class PrecisionWaiter {
public:
    explicit PrecisionWaiter(double = 0.001) noexcept {}
    PrecisionWaiter(const PrecisionWaiter&) = delete;
    PrecisionWaiter& operator=(const PrecisionWaiter&) = delete;
    double Wait(double seconds, bool alertable = false) noexcept
    {
        if (seconds > 0.0) SleepEx(static_cast<DWORD>(seconds * 1000.0), alertable ? TRUE : FALSE);
        return seconds;
    }
};

} // namespace pmon::util

#endif // NY_PRESENTMON_SHIM_PRECISIONWAITER_H
