/**
 * @file PairingQr.cpp
 * @author Marcos Henrique
 * @date 30/11/2026
 */
#include "PairingQr.hpp"

#include <optional>

#include "qrcodegen.hpp"

namespace ny::ui::remote::qr {

namespace {

constexpr int kQuietZone = 4;

std::optional<qrcodegen::QrCode> encode(const QString& text) {
    if (text.isEmpty()) {
        return std::nullopt;
    }
    try {
        return qrcodegen::QrCode::encodeText(text.toUtf8().constData(), qrcodegen::QrCode::Ecc::MEDIUM);
    } catch (...) {
        return std::nullopt;   // texto grande demais para um QR
    }
}

} // namespace

QImage toImage(const QString& text) {
    const auto code = encode(text);
    if (!code) {
        return {};
    }
    const int size = code->getSize();
    const int full = size + 2 * kQuietZone;
    QImage img(full, full, QImage::Format_Mono);
    img.setColor(0, qRgb(255, 255, 255));
    img.setColor(1, qRgb(0, 0, 0));
    img.fill(0);
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            if (code->getModule(x, y)) {
                img.setPixel(x + kQuietZone, y + kQuietZone, 1);
            }
        }
    }
    return img;
}

QString toAscii(const QString& text) {
    const auto code = encode(text);
    if (!code) {
        return {};
    }
    const int size = code->getSize();
    const auto dark = [&](const int x, const int y) {
        return x >= 0 && y >= 0 && x < size && y < size && code->getModule(x, y);
    };
    // Fundo claro desenhado com blocos e módulo escuro como espaço: lê bem em terminal escuro.
    QString out;
    const int q = 2;   // margem reduzida para caber no terminal
    for (int y = -q; y < size + q; y += 2) {
        for (int x = -q; x < size + q; ++x) {
            const bool top = !dark(x, y);
            const bool bottom = !dark(x, y + 1);
            if (top && bottom) out += QChar(0x2588);        // █
            else if (top) out += QChar(0x2580);             // ▀
            else if (bottom) out += QChar(0x2584);          // ▄
            else out += QLatin1Char(' ');
        }
        out += QLatin1Char('\n');
    }
    return out;
}

} // namespace ny::ui::remote::qr