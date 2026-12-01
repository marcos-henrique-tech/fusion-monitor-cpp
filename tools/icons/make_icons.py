#!/usr/bin/env python3
"""
Gera os ícones do NyFusion Monitor (FM+) a partir do sprite oficial da logo.

Entrada: fm-logo-source.png (283x530) com três variantes empilhadas sobre fundo
azul-marinho: tile escuro (topo), tile claro (meio) e glifo pequeno (base).

Como o tile escuro tem a mesma cor do fundo do pôster e o glifo pequeno tem só
~28 px, o glifo é extraído do tile CLARO (maior contraste): o alfa é estimado
"desmisturando" cada pixel do branco do tile em direção à cor sólida mais
próxima. Os tiles são então redesenhados (cantos arredondados medidos no
original, mesma proporção e centralização do glifo) sem o fundo do pôster.

Saídas (em --out):
  fm-glyph.png                 glifo na resolução do original (mestre)
  fm-glyph-{16,20,24}.png      glifo sem tile (bandeja/barra de tarefas pequenas)
  fm-tile-dark-{N}.png         tile escuro  (N = 32,40,48,64,128,256)
  fm-tile-light-{N}.png        tile claro
  fm-dark.ico / fm-light.ico   .ico multi-resolução (16-24 glifo, 32+ tile)

Uso: python3 make_icons.py fm-logo-source.png --out <dir>
Requer: Pillow, numpy, scipy.
"""
import argparse
import io
import struct
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter
from scipy import ndimage

# Geometria medida no sprite original (tile claro).
LIGHT_TILE_BOX = (74, 265, 201, 397)          # x0, y0, x1, y1 (inclusive)
LIGHT_TILE_RGB = np.array([243.0, 243.0, 245.0])
DARK_TILE_RGB = (15, 36, 60)                  # #0F243C, igual ao tile escuro do original
CORNER_RATIO = 0.19                           # raio ≈ 22-24 px num tile de ~128 px
SMALL_SIZES = (16, 20, 24)
TILE_SIZES = (32, 40, 48, 64, 128, 256)
SS = 4                                        # supersampling dos tiles


def extract_glyph(src_path: Path):
    src = np.array(Image.open(src_path).convert("RGB")).astype(float)
    x0, y0, x1, y1 = LIGHT_TILE_BOX
    tile = src[y0:y1 + 1, x0:x1 + 1]
    h, w, _ = tile.shape

    inner = Image.new("L", (w, h), 0)
    ImageDraw.Draw(inner).rounded_rectangle((5, 5, w - 6, h - 6), radius=18, fill=255)
    inner = np.array(inner) > 0

    dv = tile - LIGHT_TILE_RGB
    dist = np.sqrt((dv ** 2).sum(2))
    solid = (dist > 150) & inner
    # Núcleo = sólido erodido: pixels de borda (misturados com o branco do tile) não
    # entram como cor de referência, senão viram franja clara sobre o tile escuro.
    core = ndimage.binary_erosion(solid, iterations=1)
    _, (iy, ix) = ndimage.distance_transform_edt(~core, return_indices=True)
    fg = tile[iy, ix]
    fv = fg - LIGHT_TILE_RGB
    alpha = np.clip((dv * fv).sum(2) / np.maximum((fv ** 2).sum(2), 1.0), 0.0, 1.0)
    alpha[dist < 12] = 0.0
    alpha[~inner] = 0.0
    alpha[core] = 1.0
    # Respingos claros de compressão nas bordas: atenua alfa baixo isolado.
    alpha = np.where(alpha < 0.35, alpha * 0.5, alpha)
    rgb = np.where(core[..., None], tile, fg)

    ys, xs = np.where(alpha > 0.02)
    gx0, gx1, gy0, gy1 = xs.min(), xs.max(), ys.min(), ys.max()
    rgba = np.dstack([rgb, alpha * 255.0]).clip(0, 255).astype(np.uint8)
    glyph = Image.fromarray(rgba[gy0:gy1 + 1, gx0:gx1 + 1], "RGBA")
    # Proporção e centro do glifo dentro do tile (para redesenhar os tiles).
    geom = {
        "w_ratio": (gx1 - gx0 + 1) / w,
        "cx": ((gx0 + gx1) / 2 + 0.5) / w,
        "cy": ((gy0 + gy1) / 2 + 0.5) / h,
    }
    return glyph, geom


def resize_glyph(glyph: Image.Image, target_w: int, target_h_max: int) -> Image.Image:
    scale = min(target_w / glyph.width, target_h_max / glyph.height)
    size = (max(1, round(glyph.width * scale)), max(1, round(glyph.height * scale)))
    # Redimensiona em alfa pré-multiplicado para não criar halo nas bordas.
    out = glyph.convert("RGBa").resize(size, Image.LANCZOS).convert("RGBA")
    if scale > 1.0:
        # Nitidez só no alfa (no RGB criaria halo claro nas bordas).
        r, g, b, a = out.split()
        a = a.filter(ImageFilter.UnsharpMask(radius=1.0, percent=80, threshold=1))
        out = Image.merge("RGBA", (r, g, b, a))
    return out


def render_tile(glyph, geom, size: int, dark: bool) -> Image.Image:
    big = size * SS
    canvas = Image.new("RGBA", (big, big), (0, 0, 0, 0))
    margin = max(1, round(size / 32)) * SS
    box = (margin, margin, big - margin - 1, big - margin - 1)
    radius = round((big - 2 * margin) * CORNER_RATIO)
    draw = ImageDraw.Draw(canvas)
    if dark:
        draw.rounded_rectangle(box, radius=radius, fill=DARK_TILE_RGB + (255,),
                               outline=(255, 255, 255, 34), width=max(1, SS * size // 64))
    else:
        draw.rounded_rectangle(box, radius=radius, fill=tuple(int(c) for c in LIGHT_TILE_RGB) + (255,),
                               outline=(15, 36, 60, 46), width=max(1, SS * size // 64))
    tile = canvas.resize((size, size), Image.LANCZOS)

    inner = size - 2 * (margin // SS)
    gw = max(1, round(inner * geom["w_ratio"]))
    g = resize_glyph(glyph, gw, inner)
    gx = round(margin // SS + inner * geom["cx"] - g.width / 2)
    gy = round(margin // SS + inner * geom["cy"] - g.height / 2)
    tile.alpha_composite(g, (gx, gy))
    return tile


def render_small(glyph, size: int) -> Image.Image:
    canvas = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    pad = 0 if size <= 16 else 1
    g = resize_glyph(glyph, size - 2 * pad, size - 2 * pad)
    canvas.alpha_composite(g, ((size - g.width) // 2, (size - g.height) // 2))
    return canvas


def write_ico(path: Path, images):
    """ICO com entradas PNG (suportado desde o Windows Vista, aceito pelo rc.exe)."""
    blobs = []
    for im in images:
        buf = io.BytesIO()
        im.save(buf, format="PNG", optimize=True)
        blobs.append((im.width, im.height, buf.getvalue()))
    header = struct.pack("<HHH", 0, 1, len(blobs))
    offset = 6 + 16 * len(blobs)
    entries, data = b"", b""
    for w, h, blob in blobs:
        entries += struct.pack("<BBBBHHII", w % 256, h % 256, 0, 0, 1, 32, len(blob), offset)
        offset += len(blob)
        data += blob
    path.write_bytes(header + entries + data)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("source", type=Path)
    ap.add_argument("--out", type=Path, required=True)
    args = ap.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)

    glyph, geom = extract_glyph(args.source)
    glyph.save(args.out / "fm-glyph.png", optimize=True)

    small = {s: render_small(glyph, s) for s in SMALL_SIZES}
    for s, im in small.items():
        im.save(args.out / f"fm-glyph-{s}.png", optimize=True)

    for variant, dark in (("dark", True), ("light", False)):
        tiles = {s: render_tile(glyph, geom, s, dark) for s in TILE_SIZES}
        for s, im in tiles.items():
            im.save(args.out / f"fm-tile-{variant}-{s}.png", optimize=True)
        write_ico(args.out / f"fm-{variant}.ico", [small[s] for s in SMALL_SIZES] + [tiles[s] for s in TILE_SIZES])
    print("glyph", glyph.size, "geom", {k: round(v, 3) for k, v in geom.items()})


if __name__ == "__main__":
    main()
