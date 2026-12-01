#pragma once
/**
 * @file PdhThermalZoneReader.hpp
 * @author Marcos Henrique
 * @date 01/12/2026
 * @brief Temperatura das zonas térmicas ACPI via PDH, sem driver e sem elevação.
 *
 * Usa PdhAddEnglishCounter (nomes em inglês, independentes do idioma do Windows):
 *   \Thermal Zone Information(*)\High Precision Temperature  (décimos de Kelvin)
 *   \Thermal Zone Information(*)\Temperature                 (Kelvin, ou décimos)
 *
 * Muitos desktops/workstations não publicam instâncias; neste caso read() fica vazio.
 * O valor é aproximado (não é o DTS/Tctl do pacote).
 */
#ifndef NY_FUSION_MONITOR_PDHTHERMALZONEREADER_HPP
#define NY_FUSION_MONITOR_PDHTHERMALZONEREADER_HPP

#include <optional>
#include <string>

namespace ny::infra::windows::reader {

    class PdhThermalZoneReader {
    public:
        struct Reading {
            double celsius{ 0.0 };
            std::string instance; ///< nome da instância PDH, quando houver
        };

        PdhThermalZoneReader();
        ~PdhThermalZoneReader();

        PdhThermalZoneReader(const PdhThermalZoneReader&) = delete;
        PdhThermalZoneReader& operator=(const PdhThermalZoneReader&) = delete;

        [[nodiscard]] bool available() const noexcept { return m_available; }
        [[nodiscard]] std::optional<Reading> read();

    private:
        void* m_query{ nullptr };       // PDH_HQUERY
        void* m_highPrecision{ nullptr };
        void* m_temperature{ nullptr };
        bool m_available{ false };
        bool m_loggedEmpty{ false };
        bool m_loggedValue{ false };
    };

}

#endif // NY_FUSION_MONITOR_PDHTHERMALZONEREADER_HPP
