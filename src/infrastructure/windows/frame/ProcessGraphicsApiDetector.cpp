/**
 * @file ProcessGraphicsApiDetector.cpp
 * @author Marcos Henrique
 * @date 29/11/2026
 */
#include "windows/frame/ProcessGraphicsApiDetector.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#  define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#  define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>

#include <algorithm>
#include <cwctype>
#include <iterator>
#include <vector>

#pragma comment(lib, "psapi.lib")

namespace ny::infra::windows::frame {

namespace {

std::wstring lower(std::wstring s)
{
    for (auto& c : s) c = static_cast<wchar_t>(std::towlower(c));
    return s;
}

std::string narrow(const std::wstring& w)
{
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<size_t>(n > 0 ? n : 0), '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), out.data(), n, nullptr, nullptr);
    return out;
}

} // namespace

GraphicsModules scanProcessGraphicsModules(std::uint32_t pid)
{
    GraphicsModules m;
    if (pid == 0) return m;

    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_VM_READ, FALSE, pid);
    if (!process) return m;

    std::vector<HMODULE> modules(512);
    DWORD needed = 0;
    for (int attempt = 0; attempt < 3; ++attempt) {
        const DWORD bytes = static_cast<DWORD>(modules.size() * sizeof(HMODULE));
        if (!EnumProcessModulesEx(process, modules.data(), bytes, &needed, LIST_MODULES_ALL)) {
            needed = 0;
            break;
        }
        if (needed <= bytes) break;
        modules.resize(needed / sizeof(HMODULE) + 32);
    }

    if (needed > 0) {
        m.scanned = true;
        const size_t count = std::min<size_t>(needed / sizeof(HMODULE), modules.size());
        wchar_t name[MAX_PATH];
        for (size_t i = 0; i < count; ++i) {
            if (GetModuleBaseNameW(process, modules[i], name, MAX_PATH) == 0) continue;
            const std::wstring n = lower(name);
            if (n == L"dxgi.dll")           m.dxgi = true;
            else if (n == L"d3d9.dll")      m.d3d9 = true;
            else if (n == L"d3d10.dll" || n == L"d3d10_1.dll") m.d3d10 = true;
            else if (n == L"d3d11.dll")     m.d3d11 = true;
            else if (n == L"d3d12.dll")     m.d3d12 = true;
            else if (n == L"vulkan-1.dll")  m.vulkan = true;
            else if (n == L"opengl32.dll")  m.opengl = true;
            else if (n == L"opencl.dll")    m.opencl = true;
        }
    }

    CloseHandle(process);
    return m;
}

std::string describeGraphicsApi(const GraphicsModules& m, PresentRuntimeHint hint)
{
    switch (hint) {
    case PresentRuntimeHint::Dxgi:
        if (m.d3d12) return "Direct3D 12";
        if (m.d3d11) return "Direct3D 11";
        if (m.d3d10) return "Direct3D 10";
        return "DXGI";
    case PresentRuntimeHint::D3D9:
        return "Direct3D 9";
    case PresentRuntimeHint::Other:
        // Present direto no DxgKrnl: Vulkan/OpenGL (ou D3D via interop).
        if (m.vulkan) return "Vulkan";
        if (m.opengl) return "OpenGL";
        if (m.d3d12)  return "Direct3D 12";
        if (m.d3d11)  return "Direct3D 11";
        return "Outra (DxgKrnl)";
    case PresentRuntimeHint::Unknown:
    default:
        break;
    }

    // Sem presents ainda: só pelos módulos carregados.
    if (m.d3d12)  return "Direct3D 12";
    if (m.d3d11)  return "Direct3D 11";
    if (m.d3d10)  return "Direct3D 10";
    if (m.d3d9)   return "Direct3D 9";
    if (m.vulkan) return "Vulkan";
    if (m.opengl) return "OpenGL";
    if (m.opencl) return "OpenCL (computação, sem FPS)";
    return {};
}

std::string processImageName(std::uint32_t pid)
{
    if (pid == 0) return {};
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process) return {};
    wchar_t path[MAX_PATH * 2];
    DWORD size = static_cast<DWORD>(std::size(path));
    std::string result;
    if (QueryFullProcessImageNameW(process, 0, path, &size)) {
        std::wstring full(path, size);
        const auto slash = full.find_last_of(L"\\/");
        result = narrow(slash == std::wstring::npos ? full : full.substr(slash + 1));
    }
    CloseHandle(process);
    return result;
}

} // namespace ny::infra::windows::frame
