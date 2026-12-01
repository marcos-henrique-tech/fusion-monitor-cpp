// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * NyFusion Monitor
 * Copyright (C) 2026 Nyfari
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Header File Name: WmiTemperatureReader.hpp
 * Source File Name: WmiTemperatureReader.cpp
 * Created by
 * @author Marcos Henrique
 * @date 12/02/2026
 */
#include "WmiTemperatureReader.hpp"
#include "../include/ny/log/Logger.hpp"

#include <windows.h>
#include <wbemidl.h>
#include <comdef.h>
#include <vector>
#include <string>
#include <optional>
#include <limits>
#include <cmath>

#pragma comment(lib, "wbemuuid.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "oleaut32.lib")

namespace ny::infra::windows::reader {

    namespace {
        // RAII para inicialização COM (multithreaded). Não falha se outro componente já inicializou.
        class ComInit {
        public:
            ComInit() : ok(false) {
                HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
                if (SUCCEEDED(hr) || hr == RPC_E_CHANGED_MODE) {
                    ok = SUCCEEDED(hr);
                }
                // Tenta inicializar segurança; não falha se já foi inicializado.
                HRESULT secHr = CoInitializeSecurity(
                    nullptr, -1, nullptr, nullptr,
                    RPC_C_AUTHN_LEVEL_DEFAULT, RPC_C_IMP_LEVEL_IMPERSONATE,
                    nullptr, EOAC_NONE, nullptr);
                (void)secHr;
            }
            ~ComInit() {
                CoUninitialize();
            }
            bool initialized() const noexcept { return ok; }
        private:
            bool ok;
        };

        // Converte VARIANT para double quando possível
        static std::optional<double> VariantToDouble(const VARIANT& vt) {
            if (vt.vt == VT_I4) return static_cast<double>(vt.lVal);
            if (vt.vt == VT_UI4) return static_cast<double>(vt.ulVal);
            if (vt.vt == VT_R4) return static_cast<double>(vt.fltVal);
            if (vt.vt == VT_R8) return static_cast<double>(vt.dblVal);
            if (vt.vt == VT_BSTR && vt.bstrVal != nullptr) {
                try {
                    _bstr_t b(vt.bstrVal);
                    std::wstring ws = static_cast<const wchar_t*>(b);
                    if (!ws.empty()) {
                        size_t idx = 0;
                        double d = std::stod(ws, &idx);
                        return d;
                    }
                }
                catch (...) {
                    return std::nullopt;
                }
            }
            return std::nullopt;
        }

        // Heurística para converter valores brutos WMI para Celsius
        static std::optional<double> ConvertRawToCelsius(double raw) {
            // Se raw muito grande, provavelmente décimos de Kelvin (ex: 3000 -> 300.0K)
            if (raw > 1000.0) {
                return (raw / 10.0) - 273.15;
            }
            // Kelvin inteiro
            if (raw > 200.0) {
                return raw - 273.15;
            }
            // Celsius plausível
            if (raw > -100.0 && raw < 200.0) {
                return raw;
            }
            // fallback: tentar décimos de Kelvin
            if (raw > 0.0) {
                return (raw / 10.0) - 273.15;
            }
            return std::nullopt;
        }

        static std::optional<double> ConvertHighPrecisionToCelsius(double raw) {
            const double celsius = (raw / 10.0) - 273.15;
            if (celsius >= 1.0 && celsius <= 115.0 && std::isfinite(celsius)) {
                return celsius;
            }
            return std::nullopt;
        }

        static std::optional<double> ClampPlausibleCelsius(std::optional<double> celsius) {
            if (celsius && (*celsius < 1.0 || *celsius > 115.0 || !std::isfinite(*celsius))) {
                return std::nullopt;
            }
            return celsius;
        }

        static std::optional<double> QueryBestTemperature(
            IWbemLocator* locator,
            const wchar_t* namespacePath,
            const wchar_t* wql,
            const std::vector<std::wstring>& props)
        {
            if (locator == nullptr) {
                return std::nullopt;
            }

            IWbemServices* services = nullptr;
            HRESULT hr = locator->ConnectServer(
                _bstr_t(namespacePath), nullptr, nullptr, nullptr, 0, nullptr, nullptr, &services);
            if (FAILED(hr) || services == nullptr) {
                return std::nullopt;
            }

            hr = CoSetProxyBlanket(
                services,
                RPC_C_AUTHN_WINNT, RPC_C_AUTHZ_NONE, nullptr,
                RPC_C_AUTHN_LEVEL_CALL, RPC_C_IMP_LEVEL_IMPERSONATE,
                nullptr, EOAC_NONE);
            if (FAILED(hr)) {
                services->Release();
                return std::nullopt;
            }

            IEnumWbemClassObject* enumerator = nullptr;
            const BSTR queryLang = SysAllocString(L"WQL");
            const BSTR query = SysAllocString(wql);
            hr = services->ExecQuery(
                queryLang,
                query,
                WBEM_FLAG_FORWARD_ONLY | WBEM_FLAG_RETURN_IMMEDIATELY,
                nullptr,
                &enumerator);
            SysFreeString(queryLang);
            SysFreeString(query);
            if (FAILED(hr) || enumerator == nullptr) {
                services->Release();
                return std::nullopt;
            }

            double bestC = std::numeric_limits<double>::lowest();
            IWbemClassObject* obj = nullptr;
            ULONG returned = 0;
            while (SUCCEEDED(enumerator->Next(WBEM_INFINITE, 1, &obj, &returned)) && returned == 1) {
                for (const auto& prop : props) {
                    VARIANT vtProp;
                    VariantInit(&vtProp);
                    const HRESULT getHr = obj->Get(prop.c_str(), 0, &vtProp, nullptr, nullptr);
                    if (SUCCEEDED(getHr) && vtProp.vt != VT_EMPTY && vtProp.vt != VT_NULL) {
                        if (auto rawOpt = VariantToDouble(vtProp)) {
                            auto cOpt = (prop == L"HighPrecisionTemperature")
                                ? ConvertHighPrecisionToCelsius(*rawOpt)
                                : ClampPlausibleCelsius(ConvertRawToCelsius(*rawOpt));
                            if (cOpt && *cOpt > bestC) {
                                bestC = *cOpt;
                            }
                        }
                    }
                    VariantClear(&vtProp);
                }
                obj->Release();
                obj = nullptr;
            }

            enumerator->Release();
            services->Release();
            if (bestC == std::numeric_limits<double>::lowest()) {
                return std::nullopt;
            }
            return bestC;
        }
    } // namespace

    std::optional<double> WmiTemperatureReader::readTemperatureCelsius() const {
        using ny::log::Logger;
        Logger::log(ny::log::Level::Debug, "WmiTemperatureReader", "Starting WMI temperature read");

        ComInit com;

        IWbemLocator* locator = nullptr;
        HRESULT hr = CoCreateInstance(
            CLSID_WbemLocator, nullptr, CLSCTX_INPROC_SERVER,
            IID_IWbemLocator, reinterpret_cast<LPVOID*>(&locator));
        if (FAILED(hr) || locator == nullptr) {
            Logger::log(ny::log::Level::Warn, "WmiTemperatureReader", "CoCreateInstance(WbemLocator) failed: " + std::to_string(hr));
            return std::nullopt;
        }

        const auto msacpi = QueryBestTemperature(
            locator,
            L"ROOT\\WMI",
            L"SELECT * FROM MSAcpi_ThermalZoneTemperature",
            { L"CurrentTemperature", L"Temperature", L"CurrentReading" });
        if (msacpi.has_value()) {
            Logger::log(ny::log::Level::Info, "WmiTemperatureReader",
                "WMI MSAcpi temperature read: " + std::to_string(*msacpi) + " C");
            locator->Release();
            return msacpi;
        }

        const auto perf = QueryBestTemperature(
            locator,
            L"ROOT\\CIMV2",
            L"SELECT * FROM Win32_PerfFormattedData_Counters_ThermalZoneInformation",
            { L"HighPrecisionTemperature", L"Temperature" });
        locator->Release();
        if (perf.has_value()) {
            Logger::log(ny::log::Level::Info, "WmiTemperatureReader",
                "WMI ThermalZoneInformation temperature read: " + std::to_string(*perf) + " C");
            return perf;
        }

        Logger::log(ny::log::Level::Debug, "WmiTemperatureReader", "No valid temperature found via WMI");
        return std::nullopt;
    }

} // namespace ny::infra::windows::reader
