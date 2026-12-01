// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * @file AdlGpuReader.cpp
 * @author Marcos Henrique
 * @date 29/11/2026
 */
#include "AdlGpuReader.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <set>
#include <vector>

#include "windows/readers/gpu/AdlApi.hpp"
#include "ny/log/Logger.hpp"

namespace ny::infra::windows::reader {

    namespace {
        void* __stdcall adlAlloc(int size) {
            return std::malloc(static_cast<std::size_t>(size));
        }

        bool isAmdVendor(int vendorId) {
            // A ADL reporta o vendor como 1002 (decimal); aceita também 0x1002.
            return vendorId == 1002 || vendorId == 0x1002;
        }

        template <typename T>
        T load(HMODULE dll, const char* name) {
            return reinterpret_cast<T>(reinterpret_cast<void*>(GetProcAddress(dll, name)));
        }

        std::uint64_t nowFileTime() {
            FILETIME ft{};
            GetSystemTimeAsFileTime(&ft);
            return (static_cast<std::uint64_t>(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;
        }
    } // namespace

    struct AdlGpuReader::Impl {
        HMODULE dll{ nullptr };
        adl::Context context{ nullptr };

        adl::Main_Control_Create mainCreate{};
        adl::Main_Control_Destroy mainDestroy{};
        adl::Adapter_NumberOfAdapters_Get numberOfAdapters{};
        adl::Adapter_AdapterInfo_Get adapterInfoGet{};
        adl::Adapter_Active_Get adapterActive{};
        adl::GcnAsicInfo_Get gcnInfo{};
        adl::Adapter_MemoryInfoX4_Get memoryInfoX4{};
        adl::Adapter_DedicatedVRAMUsage_Get dedicatedVramUsage{};
        adl::Adapter_PMLog_Support_Get pmLogSupport{};
        adl::Device_PMLog_Device_Create pmLogDeviceCreate{};
        adl::Device_PMLog_Device_Destroy pmLogDeviceDestroy{};
        adl::Adapter_PMLog_Start pmLogStart{};
        adl::Adapter_PMLog_Stop pmLogStop{};
        adl::New_QueryPMLogData_Get queryPmLog{};

        int adapterIndex{ -1 };
        int familyId{ 0 };
        std::string name;
        std::uint32_t totalVramMB{ 0 };

        adl::DeviceHandle device{ 0 };
        bool pmLogStarted{ false };
        adl::PmLogSupportInfo support{};
        adl::PmLogStartOutput startOutput{};

        std::string status{ "não inicializado" };
        std::mutex mutex;

        bool init();
        void startPmLog();
        void shutdown();

        bool pmLogSupports(unsigned short sensor) const;
        /// Valor de um sensor: PMLog compartilhado, senão QueryPMLogData.
        std::optional<int> sensor(unsigned short id, const adl::PmLogData* shared, bool sharedValid,
                                  const adl::PmLogDataOutput* legacy) const;
    };

    bool AdlGpuReader::Impl::init() {
        wchar_t systemDir[MAX_PATH]{};
        GetSystemDirectoryW(systemDir, MAX_PATH);
        std::wstring path = std::wstring(systemDir) + L"\\atiadlxx.dll";
        dll = LoadLibraryExW(path.c_str(), nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!dll) {
            status = "atiadlxx.dll não encontrada (driver AMD ausente)";
            return false;
        }

        mainCreate = load<adl::Main_Control_Create>(dll, "ADL2_Main_Control_Create");
        mainDestroy = load<adl::Main_Control_Destroy>(dll, "ADL2_Main_Control_Destroy");
        numberOfAdapters = load<adl::Adapter_NumberOfAdapters_Get>(dll, "ADL2_Adapter_NumberOfAdapters_Get");
        adapterInfoGet = load<adl::Adapter_AdapterInfo_Get>(dll, "ADL2_Adapter_AdapterInfo_Get");
        adapterActive = load<adl::Adapter_Active_Get>(dll, "ADL2_Adapter_Active_Get");
        gcnInfo = load<adl::GcnAsicInfo_Get>(dll, "ADL2_GcnAsicInfo_Get");
        memoryInfoX4 = load<adl::Adapter_MemoryInfoX4_Get>(dll, "ADL2_Adapter_MemoryInfoX4_Get");
        dedicatedVramUsage = load<adl::Adapter_DedicatedVRAMUsage_Get>(dll, "ADL2_Adapter_DedicatedVRAMUsage_Get");
        pmLogSupport = load<adl::Adapter_PMLog_Support_Get>(dll, "ADL2_Adapter_PMLog_Support_Get");
        pmLogDeviceCreate = load<adl::Device_PMLog_Device_Create>(dll, "ADL2_Device_PMLog_Device_Create");
        pmLogDeviceDestroy = load<adl::Device_PMLog_Device_Destroy>(dll, "ADL2_Device_PMLog_Device_Destroy");
        pmLogStart = load<adl::Adapter_PMLog_Start>(dll, "ADL2_Adapter_PMLog_Start");
        pmLogStop = load<adl::Adapter_PMLog_Stop>(dll, "ADL2_Adapter_PMLog_Stop");
        queryPmLog = load<adl::New_QueryPMLogData_Get>(dll, "ADL2_New_QueryPMLogData_Get");

        if (!mainCreate || !mainDestroy || !numberOfAdapters || !adapterInfoGet) {
            status = "atiadlxx.dll sem as funções ADL2 básicas";
            return false;
        }
        if (mainCreate(adlAlloc, 1, &context) != adl::kOk || !context) {
            status = "ADL2_Main_Control_Create falhou";
            context = nullptr;
            return false;
        }

        int count = 0;
        if (numberOfAdapters(context, &count) != adl::kOk || count <= 0) {
            status = "nenhum adaptador AMD";
            return false;
        }

        std::vector<adl::AdapterInfo> adapters(static_cast<std::size_t>(count));
        for (auto& a : adapters) {
            a.size = sizeof(adl::AdapterInfo);
        }
        if (adapterInfoGet(context, adapters.data(), static_cast<int>(adapters.size() * sizeof(adl::AdapterInfo))) != adl::kOk) {
            status = "ADL2_Adapter_AdapterInfo_Get falhou";
            return false;
        }

        // Um adaptador lógico por saída de vídeo: deduplicar por barramento PCI
        // e escolher a GPU AMD com mais VRAM (dGPU antes de iGPU).
        std::set<int> seenBuses;
        long long bestVram = -1;
        for (const auto& a : adapters) {
            if (!isAmdVendor(a.vendorId) || !seenBuses.insert(a.busNumber).second) {
                continue;
            }
            if (adapterActive) {
                int active = 0;
                if (adapterActive(context, a.adapterIndex, &active) == adl::kOk && !active && a.present == 0) {
                    continue;
                }
            }
            long long vram = 0;
            if (memoryInfoX4) {
                adl::MemoryInfoX4 mem{};
                if (memoryInfoX4(context, a.adapterIndex, &mem) == adl::kOk) {
                    vram = mem.memorySizeBytes;
                }
            }
            if (vram > bestVram) {
                bestVram = vram;
                adapterIndex = a.adapterIndex;
                name.assign(a.adapterName, strnlen(a.adapterName, adl::kMaxPath));
                totalVramMB = vram > 0 ? static_cast<std::uint32_t>(vram / (1024 * 1024)) : 0;
            }
        }

        if (adapterIndex < 0) {
            status = "nenhuma GPU AMD encontrada pela ADL";
            return false;
        }

        if (gcnInfo) {
            adl::GcnInfo info{};
            if (gcnInfo(context, adapterIndex, &info) == adl::kOk) {
                familyId = info.asicFamilyId;
            }
        }

        startPmLog();

        status = name + " (adaptador " + std::to_string(adapterIndex) + ", família " + std::to_string(familyId)
            + ", " + (pmLogStarted ? "PMLog compartilhado" : (queryPmLog ? "QueryPMLogData" : "sem PMLog")) + ")";
        return true;
    }

    void AdlGpuReader::Impl::startPmLog() {
        if (familyId != 0 && familyId < adl::kFamilyVega) {
            return; // GCN antigo: PMLog não suportado
        }
        if (!pmLogSupport || !pmLogDeviceCreate || !pmLogStart) {
            return;
        }
        if (pmLogDeviceCreate(context, adapterIndex, &device) != adl::kOk) {
            device = 0;
            return;
        }
        if (pmLogSupport(context, adapterIndex, &support) != adl::kOk) {
            return;
        }

        adl::PmLogStartInput input{};
        int i = 0;
        for (; i < adl::kPmLogMaxSupported - 1 && support.sensors[i] != adl::kSensorListEnd; ++i) {
            input.sensors[i] = support.sensors[i];
        }
        input.sensors[i] = adl::kSensorListEnd;
        input.sampleRateMs = 1000;

        if (pmLogStart(context, adapterIndex, &input, &startOutput, device) == adl::kOk
            && startOutput.loggingAddress != nullptr) {
            pmLogStarted = true;
        }
    }

    void AdlGpuReader::Impl::shutdown() {
        if (context) {
            if (pmLogStarted && pmLogStop) {
                pmLogStop(context, adapterIndex, device);
            }
            if (device != 0 && pmLogDeviceDestroy) {
                pmLogDeviceDestroy(context, device);
            }
            mainDestroy(context);
            context = nullptr;
        }
        pmLogStarted = false;
        device = 0;
        if (dll) {
            FreeLibrary(dll);
            dll = nullptr;
        }
    }

    bool AdlGpuReader::Impl::pmLogSupports(unsigned short id) const {
        for (int i = 0; i < adl::kPmLogMaxSupported && support.sensors[i] != adl::kSensorListEnd; ++i) {
            if (support.sensors[i] == id) {
                return true;
            }
        }
        return false;
    }

    std::optional<int> AdlGpuReader::Impl::sensor(unsigned short id, const adl::PmLogData* shared, bool sharedValid,
                                                  const adl::PmLogDataOutput* legacy) const {
        if (shared && sharedValid && pmLogSupports(id)) {
            for (int k = 0; k < adl::kPmLogMaxSupported; ++k) {
                const unsigned int sensorId = shared->values[k][0];
                if (sensorId == adl::kSensorListEnd) {
                    break;
                }
                if (sensorId == id) {
                    return static_cast<int>(shared->values[k][1]);
                }
            }
        }
        if (legacy && id < adl::kPmLogMaxSensors && legacy->sensors[id].supported != 0) {
            return legacy->sensors[id].value;
        }
        return std::nullopt;
    }

    AdlGpuReader::AdlGpuReader() : m_impl(std::make_unique<Impl>()) {
        if (!m_impl->init()) {
            ny::log::Logger::log(ny::log::Level::Info, "AdlGpuReader", "ADL indisponível: " + m_impl->status);
            m_impl->shutdown();
        } else {
            ny::log::Logger::log(ny::log::Level::Info, "AdlGpuReader", "ADL ativa: " + m_impl->status);
        }
    }

    AdlGpuReader::~AdlGpuReader() {
        if (m_impl) {
            m_impl->shutdown();
        }
    }

    bool AdlGpuReader::isAvailable() const noexcept {
        return m_impl && m_impl->context != nullptr && m_impl->adapterIndex >= 0;
    }

    std::string AdlGpuReader::status() const {
        return m_impl ? m_impl->status : std::string{};
    }

    int AdlGpuReader::asicFamilyId() const noexcept {
        return m_impl ? m_impl->familyId : 0;
    }

    std::optional<GpuTelemetrySample> AdlGpuReader::read() {
        if (!isAvailable()) {
            return std::nullopt;
        }
        Impl& d = *m_impl;
        std::lock_guard lock(d.mutex);

        // Bloco compartilhado do PMLog (copiado para não ler enquanto o driver escreve)
        adl::PmLogData shared{};
        bool sharedValid = false;
        if (d.pmLogStarted) {
            std::memcpy(&shared, d.startOutput.loggingAddress, sizeof(shared));
            const std::uint64_t now = nowFileTime();
            constexpr std::uint64_t k72h = 72ull * 3600ull * 10'000'000ull; // tolera horário local/UTC
            sharedValid = shared.lastUpdated != 0
                && shared.activeSampleRate <= 86'400'000u
                && (shared.lastUpdated > now ? shared.lastUpdated - now : now - shared.lastUpdated) < k72h;
        }

        adl::PmLogDataOutput legacyData{};
        const adl::PmLogDataOutput* legacy = nullptr;
        if (!sharedValid && d.queryPmLog) {
            legacyData.size = sizeof(legacyData);
            if (d.queryPmLog(d.context, d.adapterIndex, &legacyData) == adl::kOk) {
                legacy = &legacyData;
            }
        }

        auto get = [&](unsigned short id) { return d.sensor(id, &shared, sharedValid, legacy); };
        auto positive = [](std::optional<int> v) { return (v && *v > 0) ? v : std::nullopt; };

        GpuTelemetrySample s;
        s.name = d.name;
        s.totalVramMB = d.totalVramMB;

        if (auto v = get(adl::ActivityGfx); v && *v >= 0 && *v <= 100) s.usagePercent = *v;
        if (auto v = get(adl::ClkGfx); v && *v >= 0) s.clockMHz = *v;

        auto edge = positive(get(adl::TemperatureEdge));
        if (!edge) edge = positive(get(adl::TemperatureGfx));
        if (edge) s.temperatureCelsius = *edge;

        auto hotspot = positive(get(adl::TemperatureHotspot));
        if (!hotspot) {
            // RDNA3 com chiplets: hotspot separado do GCD e dos MCDs
            const auto gcd = positive(get(adl::TemperatureHotspotGcd));
            const auto mcd = positive(get(adl::TemperatureHotspotMcd));
            if (gcd || mcd) hotspot = std::max(gcd.value_or(0), mcd.value_or(0));
        }
        if (hotspot) s.hotspotTemperatureCelsius = *hotspot;

        // Consumo: RDNA3/RDNA4 (família >= 145) expõem o Total Board Power;
        // nas anteriores o ASIC power. Se o preferido vier zerado, tenta o outro.
        const bool preferBoard = d.familyId >= adl::kFamilyNavi3x;
        auto power = positive(get(preferBoard ? adl::BoardPower : adl::AsicPower));
        if (!power) power = positive(get(preferBoard ? adl::AsicPower : adl::BoardPower));
        if (power) s.powerWatts = *power;

        if (auto v = get(adl::FanRpm); v && *v >= 0 && *v < 20000) s.fanRpm = *v;
        if (auto v = positive(get(adl::GfxVoltage))) s.voltageMilliVolts = *v;

        if (d.dedicatedVramUsage) {
            int usedMB = 0;
            if (d.dedicatedVramUsage(d.context, d.adapterIndex, &usedMB) == adl::kOk && usedMB >= 0) {
                s.vramUsedMB = usedMB;
            }
        }

        return s;
    }

} // namespace ny::infra::windows::reader
