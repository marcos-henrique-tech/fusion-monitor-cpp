// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * @file LhmWmiBackend.cpp
 * @author Marcos Henrique
 * @date 29/11/2026
 */
#include "LhmWmiBackend.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#define _WIN32_DCOM
#include <windows.h>
#include <comdef.h>
#include <Wbemidl.h>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <map>
#include <string>

#pragma comment(lib, "wbemuuid.lib")

namespace ny::infra::windows::lowlevel {

    namespace {
        class ComScope final {
        public:
            ComScope() {
                const HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
                m_uninit = SUCCEEDED(hr); // RPC_E_CHANGED_MODE: COM já inicializado em STA, segue assim mesmo
            }
            ~ComScope() {
                if (m_uninit) CoUninitialize();
            }
        private:
            bool m_uninit{ false };
        };

        template <typename T>
        struct ComPtr {
            T* p{ nullptr };
            ~ComPtr() { if (p) p->Release(); }
            T** operator&() { return &p; }
            T* operator->() const { return p; }
            explicit operator bool() const { return p != nullptr; }
        };

        std::string narrow(const wchar_t* w) {
            if (!w) return {};
            const int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
            if (n <= 1) return {};
            std::string s(static_cast<std::size_t>(n - 1), '\0');
            WideCharToMultiByte(CP_UTF8, 0, w, -1, s.data(), n, nullptr, nullptr);
            return s;
        }

        std::string getString(IWbemClassObject* obj, const wchar_t* prop) {
            VARIANT v;
            VariantInit(&v);
            std::string out;
            if (SUCCEEDED(obj->Get(prop, 0, &v, nullptr, nullptr)) && v.vt == VT_BSTR) {
                out = narrow(v.bstrVal);
            }
            VariantClear(&v);
            return out;
        }

        std::optional<double> getNumber(IWbemClassObject* obj, const wchar_t* prop) {
            VARIANT v;
            VariantInit(&v);
            std::optional<double> out;
            if (SUCCEEDED(obj->Get(prop, 0, &v, nullptr, nullptr))) {
                switch (v.vt) {
                    case VT_R4: out = static_cast<double>(v.fltVal); break;
                    case VT_R8: out = v.dblVal; break;
                    case VT_I4: out = static_cast<double>(v.lVal); break;
                    case VT_UI4: out = static_cast<double>(v.ulVal); break;
                    default: break;
                }
            }
            VariantClear(&v);
            return out;
        }

        /// Conecta em root\LibreHardwareMonitor. Retorna HRESULT.
        HRESULT connect(ComPtr<IWbemLocator>& locator, ComPtr<IWbemServices>& services) {
            HRESULT hr = CoCreateInstance(CLSID_WbemLocator, nullptr, CLSCTX_INPROC_SERVER,
                IID_IWbemLocator, reinterpret_cast<void**>(&locator));
            if (FAILED(hr)) return hr;

            hr = locator->ConnectServer(_bstr_t(L"ROOT\\LibreHardwareMonitor"), nullptr, nullptr, nullptr,
                0, nullptr, nullptr, &services);
            if (FAILED(hr)) return hr;

            return CoSetProxyBlanket(services.p, RPC_C_AUTHN_WINNT, RPC_C_AUTHZ_NONE, nullptr,
                RPC_C_AUTHN_LEVEL_CALL, RPC_C_IMP_LEVEL_IMPERSONATE, nullptr, EOAC_NONE);
        }

        bool isCpuHardware(const std::string& parent) {
            return parent.rfind("/intelcpu", 0) == 0 || parent.rfind("/amdcpu", 0) == 0;
        }
    } // namespace

    bool LhmWmiBackend::probe() {
        ComScope com;
        ComPtr<IWbemLocator> locator;
        ComPtr<IWbemServices> services;
        const HRESULT hr = connect(locator, services);
        if (FAILED(hr)) {
            m_status = (hr == static_cast<HRESULT>(WBEM_E_INVALID_NAMESPACE))
                ? "LibreHardwareMonitor não está em execução (namespace WMI ausente)"
                : "falha ao conectar no WMI do LHM (HRESULT " + std::to_string(static_cast<long>(hr)) + ")";
            return false;
        }
        m_status = "conectado em root\\LibreHardwareMonitor";
        return true;
    }

    std::optional<CpuLowLevelSample> LhmWmiBackend::read() {
        ComScope com;
        ComPtr<IWbemLocator> locator;
        ComPtr<IWbemServices> services;
        if (FAILED(connect(locator, services))) {
            m_status = "LibreHardwareMonitor foi fechado";
            return std::nullopt;
        }

        ComPtr<IEnumWbemClassObject> enumerator;
        const HRESULT hr = services->ExecQuery(_bstr_t(L"WQL"),
            _bstr_t(L"SELECT Name, SensorType, Parent, Value FROM Sensor "
                    L"WHERE SensorType = 'Temperature' OR SensorType = 'Power' OR SensorType = 'Fan'"),
            WBEM_FLAG_FORWARD_ONLY | WBEM_FLAG_RETURN_IMMEDIATELY, nullptr, &enumerator);
        if (FAILED(hr)) {
            m_status = "consulta WMI falhou (HRESULT " + std::to_string(static_cast<long>(hr)) + ")";
            return std::nullopt;
        }

        CpuLowLevelSample sample;
        std::map<int, double> cores;
        std::vector<ny::domain::hardware::FanReading> cpuFans;

        for (;;) {
            ComPtr<IWbemClassObject> obj;
            ULONG returned = 0;
            if (enumerator->Next(2000, 1, &obj, &returned) != WBEM_S_NO_ERROR || returned == 0) {
                break;
            }
            const std::string name = getString(obj.p, L"Name");
            const std::string type = getString(obj.p, L"SensorType");
            const std::string parent = getString(obj.p, L"Parent");
            const auto value = getNumber(obj.p, L"Value");
            if (!value) {
                continue;
            }

            if (type == "Temperature" && isCpuHardware(parent)) {
                if (name == "CPU Package") {
                    sample.packageTemperatureCelsius = *value;
                } else if (name.rfind("CPU Core #", 0) == 0 && name.find("Distance") == std::string::npos) {
                    cores[std::atoi(name.c_str() + 10)] = *value;
                }
            } else if (type == "Power" && isCpuHardware(parent)) {
                if (name == "CPU Package") {
                    sample.packagePowerWatts = *value;
                } else if (name == "CPU Memory") {
                    sample.dramPowerWatts = *value;
                }
            } else if (type == "Fan" && *value >= 0.0) {
                ny::domain::hardware::FanReading fan{ name, static_cast<std::uint32_t>(*value + 0.5) };
                std::string lower = name;
                std::transform(lower.begin(), lower.end(), lower.begin(),
                    [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                // Ignora fans de GPU; fans com "cpu" no nome vão para o início
                if (parent.find("gpu") != std::string::npos) {
                    continue;
                }
                (lower.find("cpu") != std::string::npos ? cpuFans : sample.fans).push_back(std::move(fan));
            }
        }

        for (const auto& [index, temp] : cores) {
            sample.coreTemperaturesCelsius.push_back(temp);
        }
        sample.fans.insert(sample.fans.begin(), cpuFans.begin(), cpuFans.end());

        m_status = "conectado em root\\LibreHardwareMonitor";
        return sample;
    }

} // namespace ny::infra::windows::lowlevel
