// NyFusion Monitor
// Copyright (C) 2026 Nyfari
// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * NyFusion Monitor
 * Copyright (C) 2026 Nyfari
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Header File Name: DxgiAdapterReader.hpp
 * Source File Name: DxgiAdapterReader.cpp
 * @author Marcos Henrique
 * @date 29/11/2026
 */
#include "DxgiAdapterReader.hpp"

#include <windows.h>
#include <dxgi.h>
#include <wrl/client.h>

#include <cstdio>

namespace ny::infra::windows::reader {

    namespace {

        std::string wideToUtf8(const wchar_t* text) {
            if (text == nullptr || *text == L'\0') {
                return {};
            }
            const int size = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
            if (size <= 1) {
                return {};
            }
            std::string result(static_cast<std::size_t>(size - 1), '\0');
            WideCharToMultiByte(CP_UTF8, 0, text, -1, result.data(), size, nullptr, nullptr);
            return result;
        }

        std::string vendorName(std::uint32_t vendorId) {
            switch (vendorId) {
                case 0x1002: return "AMD";
                case 0x10DE: return "NVIDIA";
                case 0x8086: return "Intel";
                default: {
                    char buf[16]{};
                    std::snprintf(buf, sizeof(buf), "0x%04X", vendorId);
                    return buf;
                }
            }
        }

        std::string driverVersion(IDXGIAdapter1* adapter) {
            LARGE_INTEGER umd{};
            if (FAILED(adapter->CheckInterfaceSupport(__uuidof(IDXGIDevice), &umd))) {
                return {};
            }
            char buf[64]{};
            std::snprintf(buf, sizeof(buf), "%u.%u.%u.%u",
                static_cast<unsigned>(HIWORD(umd.HighPart)),
                static_cast<unsigned>(LOWORD(umd.HighPart)),
                static_cast<unsigned>(HIWORD(umd.LowPart)),
                static_cast<unsigned>(LOWORD(umd.LowPart)));
            return buf;
        }

    } // namespace

    std::optional<DxgiAdapterInfo>
    DxgiAdapterReader::readPrimaryAdapter(std::uint32_t preferredVendorId) const {
        Microsoft::WRL::ComPtr<IDXGIFactory1> factory;
        if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) {
            return std::nullopt;
        }

        Microsoft::WRL::ComPtr<IDXGIAdapter1> best;
        DXGI_ADAPTER_DESC1 bestDesc{};

        Microsoft::WRL::ComPtr<IDXGIAdapter1> adapter;
        for (UINT i = 0; factory->EnumAdapters1(i, adapter.ReleaseAndGetAddressOf()) != DXGI_ERROR_NOT_FOUND; ++i) {
            DXGI_ADAPTER_DESC1 desc{};
            if (FAILED(adapter->GetDesc1(&desc)) || (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) != 0) {
                continue;
            }

            bool better = false;
            if (!best) {
                better = true;
            } else if (preferredVendorId != 0 &&
                       desc.VendorId == preferredVendorId &&
                       bestDesc.VendorId != preferredVendorId) {
                better = true;
            } else if ((preferredVendorId == 0 || desc.VendorId == bestDesc.VendorId) &&
                       desc.DedicatedVideoMemory > bestDesc.DedicatedVideoMemory) {
                better = true;
            }

            if (better) {
                best = adapter;
                bestDesc = desc;
            }
        }

        if (!best) {
            return std::nullopt;
        }

        DxgiAdapterInfo info;
        info.name = wideToUtf8(bestDesc.Description);
        info.vendorId = bestDesc.VendorId;
        info.vendor = vendorName(bestDesc.VendorId);
        info.dedicatedVideoMemoryBytes = static_cast<std::uint64_t>(bestDesc.DedicatedVideoMemory);
        info.driverVersion = driverVersion(best.Get());
        return info;
    }

} // namespace ny::infra::windows::reader
