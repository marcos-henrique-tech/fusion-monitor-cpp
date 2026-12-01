// SPDX-License-Identifier: GPL-3.0-or-later
// Fusion Monitor — sink do shim de log do o PresentData (Intel PresentMon, MIT)
// sem a CommonUtilities completa (que puxa PresentMonAPI/serviço). Copiado pelo
// CMake para _deps/presentmon/<sha>/IntelPresentMon/CommonUtilities/.
#include "log/Log.h"

#include <windows.h>

namespace pmon::util::log {

void EmitPresentDataLog(Level level, const std::string& message) noexcept
{
    try {
        const char* tag = level <= Level::Error ? "[PresentData][erro] " : "[PresentData][aviso] ";
        std::string line = tag + message + "\n";
        OutputDebugStringA(line.c_str());
    } catch (...) {
    }
}

} // namespace pmon::util::log
