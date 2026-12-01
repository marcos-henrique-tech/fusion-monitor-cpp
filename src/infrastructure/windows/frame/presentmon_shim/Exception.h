// SPDX-License-Identifier: GPL-3.0-or-later
// Fusion Monitor — shim mínimo para compilar o PresentData (Intel PresentMon, MIT)
// sem a CommonUtilities completa (que puxa PresentMonAPI/serviço). Copiado pelo
// CMake para _deps/presentmon/<sha>/IntelPresentMon/CommonUtilities/.
#pragma once
#ifndef NY_PRESENTMON_SHIM_EXCEPTION_H
#define NY_PRESENTMON_SHIM_EXCEPTION_H
#include <exception>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <windows.h>

namespace pmon::util {

namespace str {
inline std::string ToNarrow(const std::wstring& w)
{
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<size_t>(n > 0 ? n : 0), '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), out.data(), n, nullptr, nullptr);
    return out;
}
} // namespace str

class Exception : public std::runtime_error {
public:
    Exception() : std::runtime_error("PresentData exception") {}
    explicit Exception(const std::string& msg) : std::runtime_error(msg) {}
    explicit Exception(const char* msg) : std::runtime_error(msg) {}
};

template <class E = Exception, typename... R>
E Except(R&&... args) { return E{ std::forward<R>(args)... }; }

inline std::pair<std::string, std::optional<unsigned int>> ReportException(std::string note = {}) noexcept
{
    std::string what = "unknown exception";
    try {
        if (auto p = std::current_exception()) std::rethrow_exception(p);
    } catch (const std::exception& e) {
        what = e.what();
    } catch (...) {
    }
    return { note.empty() ? what : note + ": " + what, std::nullopt };
}

} // namespace pmon::util

#define PM_DEFINE_EX_FROM(base, name) \
    class name : public base { public: using base::base; }
#define PM_DEFINE_EX(name) \
    class name : public ::pmon::util::Exception { public: using ::pmon::util::Exception::Exception; }

#endif // NY_PRESENTMON_SHIM_EXCEPTION_H
