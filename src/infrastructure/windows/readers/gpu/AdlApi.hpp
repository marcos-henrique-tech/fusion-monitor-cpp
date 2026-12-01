// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * @file AdlApi.hpp
 * @author Marcos Henrique
 * @date 29/11/2026
 *
 * @brief Declarações próprias e mínimas da AMD Display Library (ADL) usadas
 *        pelo AdlGpuReader. Não inclui nem redistribui o SDK da ADL.
 *
 * A ADL é a biblioteca que acompanha o driver AMD (atiadlxx.dll, em System32)
 * e é carregada em tempo de execução. Aqui ficam apenas o layout binário das
 * estruturas, os valores numéricos dos sensores e os tipos dos ponteiros de
 * função necessários; os valores foram conferidos com os headers públicos
 * (adl_defines.h / adl_structures.h, GPUOpen display-library).
 */
#pragma once
#ifndef NY_FUSION_MONITOR_ADLAPI_HPP
#define NY_FUSION_MONITOR_ADLAPI_HPP

#include <cstdint>

namespace ny::infra::windows::adl {

    // ── Constantes ──────────────────────────────────────────────────────────
    inline constexpr int kOk = 0;
    inline constexpr int kMaxPath = 256;
    inline constexpr int kPmLogMaxSensors = 256;   ///< ADL_PMLOG_MAX_SENSORS
    inline constexpr int kPmLogMaxSupported = 256; ///< ADL_PMLOG_MAX_SUPPORTED_SENSORS
    inline constexpr unsigned short kSensorListEnd = 0; ///< ADL_SENSOR_MAXTYPES (terminador)

    /// Ids de sensor do PMLog (ADL_PMLOG_*)
    enum PmLogSensor : unsigned short {
        ClkGfx            = 1,   ///< MHz
        ClkMem            = 2,   ///< MHz
        TemperatureEdge   = 8,   ///< °C
        TemperatureMem    = 9,
        FanRpm            = 14,
        ActivityGfx       = 19,  ///< %
        ActivityMem       = 20,
        GfxVoltage        = 21,  ///< mV
        AsicPower         = 23,  ///< W
        TemperatureHotspot = 27, ///< °C (junction)
        TemperatureGfx    = 28,
        TemperatureHotspotGcd = 50, ///< chiplets (RDNA3)
        TemperatureHotspotMcd = 51,
        BoardPower        = 73,  ///< W (Total Board Power)
    };

    /// ASICFamilyId (ADLGcnInfo). RDNA3 = 145 (Navi3x); RDNA4 (Navi4x) = 152.
    inline constexpr int kFamilyVega = 141;
    inline constexpr int kFamilyNavi3x = 145;

    // ── Estruturas (layout binário idêntico ao da ADL) ──────────────────────
    struct AdapterInfo {
        int size;
        int adapterIndex;
        char udid[kMaxPath];
        int busNumber;
        int deviceNumber;
        int functionNumber;
        int vendorId;
        char adapterName[kMaxPath];
        char displayName[kMaxPath];
        int present;
        int exist;                      // campos presentes apenas no Windows
        char driverPath[kMaxPath];
        char driverPathExt[kMaxPath];
        char pnpString[kMaxPath];
        int osDisplayIndex;
    };

    struct GcnInfo {
        int cuCount;
        int texCount;
        int ropCount;
        int asicFamilyId;
        int asicRevisionId;
    };

    struct MemoryInfoX4 {
        long long memorySizeBytes;
        char memoryType[kMaxPath];
        long long memoryBandwidth;
        long long hyperMemorySize;
        long long invisibleMemorySize;
        long long visibleMemorySize;
        long long vramVendorRevId;
        long long memoryBandwidthX2;
        long long memoryBitRateX2;
    };

    struct PmLogSupportInfo {
        unsigned short sensors[kPmLogMaxSupported];
        int reserved[16];
    };

    struct PmLogStartInput {
        unsigned short sensors[kPmLogMaxSupported];
        unsigned long sampleRateMs;
        int reserved[15];
    };

    struct PmLogStartOutput {
        union {
            void* loggingAddress;
            unsigned long long loggingAddressValue;
        };
        int reserved[14];
    };

    /// Bloco de memória compartilhada preenchido pelo driver após PMLog_Start.
    struct PmLogData {
        unsigned int version;
        unsigned int activeSampleRate;
        unsigned long long lastUpdated;           ///< FILETIME
        unsigned int values[kPmLogMaxSupported][2]; ///< pares (sensor, valor)
        unsigned int reserved[256];
    };

    struct SingleSensorData {
        int supported;
        int value;
    };

    struct PmLogDataOutput {
        int size;
        SingleSensorData sensors[kPmLogMaxSensors];
    };

    static_assert(sizeof(PmLogStartInput) == 576, "layout ADLPMLogStartInput");
    static_assert(sizeof(PmLogStartOutput) == 64, "layout ADLPMLogStartOutput");
    static_assert(sizeof(PmLogSupportInfo) == 576, "layout ADLPMLogSupportInfo");

    // ── Ponteiros de função ─────────────────────────────────────────────────
    using Context = void*;
    using DeviceHandle = unsigned int; ///< ADL_D3DKMT_HANDLE
    using MallocCallback = void* (__stdcall*)(int);

    using Main_Control_Create      = int (*)(MallocCallback, int enumConnectedAdapters, Context*);
    using Main_Control_Destroy     = int (*)(Context);
    using Adapter_NumberOfAdapters_Get = int (*)(Context, int*);
    using Adapter_AdapterInfo_Get  = int (*)(Context, AdapterInfo*, int sizeBytes);
    using Adapter_Active_Get       = int (*)(Context, int adapterIndex, int* active);
    using GcnAsicInfo_Get          = int (*)(Context, int adapterIndex, GcnInfo*);
    using Adapter_MemoryInfoX4_Get = int (*)(Context, int adapterIndex, MemoryInfoX4*);
    using Adapter_DedicatedVRAMUsage_Get = int (*)(Context, int adapterIndex, int* usedMB);
    using Adapter_PMLog_Support_Get = int (*)(Context, int adapterIndex, PmLogSupportInfo*);
    using Device_PMLog_Device_Create = int (*)(Context, int adapterIndex, DeviceHandle*);
    using Device_PMLog_Device_Destroy = int (*)(Context, DeviceHandle);
    using Adapter_PMLog_Start      = int (*)(Context, int adapterIndex, PmLogStartInput*, PmLogStartOutput*, DeviceHandle);
    using Adapter_PMLog_Stop       = int (*)(Context, int adapterIndex, DeviceHandle);
    using New_QueryPMLogData_Get   = int (*)(Context, int adapterIndex, PmLogDataOutput*);

} // namespace ny::infra::windows::adl

#endif // NY_FUSION_MONITOR_ADLAPI_HPP
