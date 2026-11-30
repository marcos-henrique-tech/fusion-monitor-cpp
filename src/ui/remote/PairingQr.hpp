#pragma once
/**
 * @file PairingQr.hpp
 * @author Marcos Henrique
 * @date 30/11/2026
 * @brief Renderização do QR de pareamento (biblioteca qrcodegen de Nayuki, MIT).
 */
#ifndef NY_FUSION_MONITOR_PAIRING_QR_HPP
#define NY_FUSION_MONITOR_PAIRING_QR_HPP

#include <QImage>
#include <QString>

namespace ny::ui::remote::qr {

/// QR (correção M) como imagem 1 px/módulo com margem de 4 módulos; nula se falhar.
[[nodiscard]] QImage toImage(const QString& text);

/// QR em texto para terminal (meio-blocos Unicode, 2 linhas de módulo por linha).
[[nodiscard]] QString toAscii(const QString& text);

} // namespace ny::ui::remote::qr

#endif // NY_FUSION_MONITOR_PAIRING_QR_HPP