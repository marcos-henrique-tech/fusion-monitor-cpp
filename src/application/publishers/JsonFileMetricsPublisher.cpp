/**
 * @file JsonFileMetricsPublisher.cpp
 * @author Marcos Henrique
 * @date 29/11/2026
 */
#include "publishers/JsonFileMetricsPublisher.hpp"

#include "serialization/MetricsSnapshotJson.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <system_error>

namespace ny::application::publishers {

JsonFileMetricsPublisher::JsonFileMetricsPublisher(std::string path) : m_path(std::move(path)) {}

void JsonFileMetricsPublisher::publish(const ny::domain::metrics::MetricsSnapshot& snapshot)
{
    const std::string json = ny::application::serialization::toJson(snapshot);
    std::lock_guard lock(m_mutex);
    const std::filesystem::path target(std::u8string(m_path.begin(), m_path.end()));
    std::filesystem::path tmp = target;
    tmp += ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) return;
        out << json << '\n';
    }
    std::error_code ec;
    std::filesystem::rename(tmp, target, ec);   // substitui de forma atômica
    if (ec) {
        std::filesystem::remove(tmp, ec);
    }
}

std::shared_ptr<JsonFileMetricsPublisher> JsonFileMetricsPublisher::fromEnvironment()
{
#if defined(_MSC_VER)
    char* value = nullptr;
    size_t len = 0;
    if (_dupenv_s(&value, &len, "NY_METRICS_DUMP") != 0 || !value) return nullptr;
    std::string path(value);
    std::free(value);
#else
    const char* value = std::getenv("NY_METRICS_DUMP");
    if (!value) return nullptr;
    std::string path(value);
#endif
    if (path.empty()) return nullptr;
    return std::make_shared<JsonFileMetricsPublisher>(std::move(path));
}

} // namespace ny::application::publishers
