/**
 * @file MetricsSnapshotJson.cpp
 * @author Marcos Henrique
 * @date 29/11/2026
 *
 * Formato (schema 1):
 * {
 *   "schema":1, "seq":N, "ts":unixMs, "hardwareValid":bool,
 *   "cpu":{ name, usage, freqMHz, tempC, pkgTempC, powerW, dramPowerW, cores, threads,
 *           coreTempsC:[..], fans:[{name,rpm}], perThread:[{id,freqMHz,usage}], source },
 *   "gpu":{ vendor, model, usage, tempC, hotspotC, freqMHz, powerW, fanRpm, voltageMv,
 *           vramUsedMB, vramTotalMB, driver },
 *   "memory":{ totalBytes, usedBytes, freeBytes, usage },
 *   "frame":{ active, pid, process, api, fps, frameTimeMs, frameTimeP99Ms,
 *             presentMode, source, status }
 * }
 */
#include "serialization/MetricsSnapshotJson.hpp"

#include <cmath>
#include <cstdio>
#include <optional>

namespace ny::application::serialization {

namespace {

class JsonWriter {
public:
    std::string out;

    void raw(const char* s) { out += s; }

    void str(const std::string& s)
    {
        out += '"';
        for (const unsigned char c : s) {
            switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                    out += buf;
                } else {
                    out += static_cast<char>(c);  // UTF-8 passa intacto
                }
            }
        }
        out += '"';
    }

    void num(double v)
    {
        if (!std::isfinite(v)) { out += "null"; return; }
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%.3f", v);
        // remove zeros à direita ("12.500" -> "12.5", "3.000" -> "3")
        std::string s(buf);
        if (s.find('.') != std::string::npos) {
            while (!s.empty() && s.back() == '0') s.pop_back();
            if (!s.empty() && s.back() == '.') s.pop_back();
        }
        out += s;
    }

    void integer(long long v) { out += std::to_string(v); }
    void uinteger(unsigned long long v) { out += std::to_string(v); }

    template <class T>
    void opt(const std::optional<T>& v)
    {
        if (!v) { out += "null"; return; }
        num(static_cast<double>(*v));
    }

    void key(const char* k, bool first = false)
    {
        if (!first) out += ',';
        out += '"';
        out += k;
        out += "\":";
    }
};

} // namespace

std::string toJson(const ny::domain::metrics::MetricsSnapshot& s)
{
    JsonWriter w;
    w.out.reserve(2048);
    w.raw("{");
    w.key("schema", true); w.integer(ny::domain::metrics::MetricsSnapshot::kSchemaVersion);
    w.key("seq");          w.uinteger(s.sequence);
    w.key("ts");           w.integer(s.timestampUnixMs);
    w.key("hardwareValid"); w.raw(s.hardwareValid ? "true" : "false");

    // ── CPU ──────────────────────────────────────────────────────────────────
    const auto& c = s.cpu;
    w.key("cpu"); w.raw("{");
    w.key("name", true); w.str(c.name);
    w.key("usage");      w.num(c.usagePercent);
    w.key("freqMHz");    w.num(c.averageFrequencyMHz);
    w.key("tempC");      if (c.temperatureCelsius > 0.0) w.num(c.temperatureCelsius); else w.raw("null");
    w.key("pkgTempC");   w.opt(c.packageTemperatureCelsius);
    w.key("powerW");     w.opt(c.powerWatts);
    w.key("dramPowerW"); w.opt(c.dramPowerWatts);
    w.key("cores");      w.integer(c.coreCount);
    w.key("threads");    w.integer(c.threadCount);
    w.key("coreTempsC"); w.raw("[");
    for (size_t i = 0; i < c.coreTemperaturesCelsius.size(); ++i) {
        if (i) w.raw(",");
        w.num(c.coreTemperaturesCelsius[i]);
    }
    w.raw("]");
    w.key("fans"); w.raw("[");
    for (size_t i = 0; i < c.fans.size(); ++i) {
        if (i) w.raw(",");
        w.raw("{"); w.key("name", true); w.str(c.fans[i].name); w.key("rpm"); w.uinteger(c.fans[i].rpm); w.raw("}");
    }
    w.raw("]");
    w.key("perThread"); w.raw("[");
    for (size_t i = 0; i < c.threads.size(); ++i) {
        if (i) w.raw(",");
        const auto& t = c.threads[i];
        w.raw("{"); w.key("id", true); w.integer(t.threadId);
        w.key("freqMHz"); w.num(t.frequencyMHz);
        w.key("usage");   w.num(t.usagePercent);
        w.raw("}");
    }
    w.raw("]");
    w.key("source"); w.str(c.sensorSource);
    w.raw("}");

    // ── GPU ──────────────────────────────────────────────────────────────────
    const auto& g = s.gpu;
    w.key("gpu"); w.raw("{");
    w.key("vendor", true); w.str(g.vendor);
    w.key("model");        w.str(g.model);
    w.key("usage");        w.opt(g.utilizationPercent);
    w.key("tempC");        w.opt(g.temperatureCelsius);
    w.key("hotspotC");     w.opt(g.hotspotTemperatureCelsius);
    w.key("freqMHz");      w.opt(g.frequencyMHz);
    w.key("powerW");       w.opt(g.powerWatts);
    w.key("fanRpm");       w.opt(g.fanRpm);
    w.key("voltageMv");    w.opt(g.coreVoltageMilliVolts);
    w.key("vramUsedMB");   w.opt(g.vramUsedMB);
    w.key("vramTotalMB");  w.uinteger(g.vramTotalMB);
    w.key("driver");       w.str(g.driverVersion);
    w.raw("}");

    // ── Memória ──────────────────────────────────────────────────────────────
    const auto& m = s.memory;
    w.key("memory"); w.raw("{");
    w.key("totalBytes", true); w.uinteger(m.totalBytes());
    w.key("usedBytes");        w.uinteger(m.usedBytes());
    w.key("freeBytes");        w.uinteger(m.freeBytes());
    w.key("usage");            w.num(m.usagePercent());
    w.raw("}");

    // ── Frame ────────────────────────────────────────────────────────────────
    const auto& f = s.frame;
    w.key("frame"); w.raw("{");
    w.key("active", true);    w.raw(f.captureActive ? "true" : "false");
    w.key("pid");             w.uinteger(f.processId);
    w.key("process");         w.str(f.processName);
    w.key("api");             w.str(f.graphicsApi);
    w.key("fps");             w.opt(f.fps);
    w.key("frameTimeMs");     w.opt(f.frameTimeMs);
    w.key("frameTimeP99Ms");  w.opt(f.frameTimeP99Ms);
    w.key("presentMode");     w.str(f.presentMode);
    w.key("source");          w.str(f.source);
    w.key("status");          w.str(f.status);
    w.raw("}");

    w.raw("}");
    return std::move(w.out);
}

} // namespace ny::application::serialization
