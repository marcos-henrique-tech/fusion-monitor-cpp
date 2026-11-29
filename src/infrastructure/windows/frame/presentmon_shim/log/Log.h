// SPDX-License-Identifier: GPL-3.0-or-later
// Fusion Monitor — shim mínimo para compilar o PresentData (Intel PresentMon, MIT)
// sem a CommonUtilities completa (que puxa PresentMonAPI/serviço). Copiado pelo
// CMake para _deps/presentmon/<sha>/IntelPresentMon/CommonUtilities/.
#pragma once
#ifndef NY_PRESENTMON_SHIM_LOG_H
#define NY_PRESENTMON_SHIM_LOG_H
#include <string>
#include <utility>

namespace pmon::util::log {

enum class Level { None = 0, Fatal, Error, Warning, Info, Performance, Debug, Verbose };

class GlobalPolicy {
public:
    static GlobalPolicy& Get() noexcept { static GlobalPolicy p; return p; }
    [[nodiscard]] Level GetLogLevel() const noexcept { return Level::Warning; }
};

// Sink: OutputDebugStringA para Warning/Error/Fatal; o resto é descartado.
void EmitPresentDataLog(Level level, const std::string& message) noexcept;

class EntryBuilder {
public:
    explicit EntryBuilder(Level level) noexcept : level_(level) {}
    EntryBuilder(Level level, std::string message) noexcept : level_(level), msg_(std::move(message)) {}
    template <class T>
    EntryBuilder(Level level, const std::pair<std::string, T>& report) noexcept : level_(level), msg_(report.first) {}
    EntryBuilder(const EntryBuilder&) = delete;
    EntryBuilder& operator=(const EntryBuilder&) = delete;
    ~EntryBuilder() { if (level_ <= Level::Warning) EmitPresentDataLog(level_, msg_); }

    template <class T> EntryBuilder& hr(T v) noexcept { msg_ += " (hr/status=" + std::to_string(static_cast<long long>(v)) + ")"; return *this; }
    EntryBuilder& hr() noexcept { return *this; }
    EntryBuilder& note(const std::string& n) noexcept { msg_ += n; return *this; }
    template <class T> EntryBuilder& code(T) noexcept { return *this; }
    EntryBuilder& diag() noexcept { return *this; }
    template <class T> EntryBuilder& pmwatch(const T&) noexcept { return *this; }
    // Permite `!!(cond) || pmlog_warn(...)` (DebugAssert).
    explicit operator bool() const noexcept { return false; }

private:
    Level level_;
    std::string msg_;
};

} // namespace pmon::util::log

#define pmlog_(lvl) ::pmon::util::log::EntryBuilder{ lvl }
#define pmlog_fatal(...) ::pmon::util::log::EntryBuilder{ ::pmon::util::log::Level::Fatal, __VA_ARGS__ }
#define pmlog_error(...) ::pmon::util::log::EntryBuilder{ ::pmon::util::log::Level::Error, __VA_ARGS__ }
#define pmlog_warn(...)  ::pmon::util::log::EntryBuilder{ ::pmon::util::log::Level::Warning, __VA_ARGS__ }
#define pmlog_info(...)  ::pmon::util::log::EntryBuilder{ ::pmon::util::log::Level::Info, __VA_ARGS__ }
#define pmlog_dbg(...)   ::pmon::util::log::EntryBuilder{ ::pmon::util::log::Level::Debug, __VA_ARGS__ }
#define pmlog_verb(...)  ::pmon::util::log::EntryBuilder{ ::pmon::util::log::Level::Verbose, __VA_ARGS__ }

#endif // NY_PRESENTMON_SHIM_LOG_H
