"""
build_assets.py - Geracao automatica de assets do Smart Encoder.

Converte os ficheiros vetoriais SVG em assets/ para os formatos usados
pela aplicacao e pelo instalador:

    assets/app_icon.svg        -> assets/app.ico   (16, 32, 48, 256)
    assets/logo_horizontal.svg -> assets/logo.png  (para a UI)

O script tenta varios motores de rasterizacao por ordem de robustez em
Windows, parando no primeiro que estiver disponivel:

    1. cairosvg               (pip install cairosvg)
    2. svglib + reportlab     (pip install svglib reportlab)  -- puro Python
    3. CLI externa            (rsvg-convert / resvg / inkscape no PATH)

Precisa sempre de Pillow para montar o .ico multi-resolucao:
    pip install pillow

Uso:
    python scripts/build_assets.py
"""
from __future__ import annotations

import io
import os
import shutil
import subprocess
import sys
from pathlib import Path

# Raiz do projeto (pasta-mae de /scripts)
ROOT = Path(__file__).resolve().parent.parent
ASSETS = ROOT / "assets"

APP_ICON_SVG = ASSETS / "app_icon.svg"
LOGO_SVG = ASSETS / "logo_horizontal.svg"
APP_ICO = ASSETS / "app.ico"
LOGO_PNG = ASSETS / "logo.png"

# Fontes raster opcionais (PNG/JPG). Quando existem, tem prioridade sobre
# os SVG -- util quando o icone/logo foram fornecidos como imagem.
APP_ICON_RASTER = [ASSETS / "app_icon.png", ASSETS / "app_icon.jpg"]
LOGO_RASTER = [ASSETS / "logo_source.png", ASSETS / "logo_horizontal.png"]

ICON_SIZES = [16, 32, 48, 256]
LOGO_WIDTH = 720
LOGO_HEIGHT = 160
# Largura alvo do logo no cabecalho da app (raster redimensionado para aqui).
LOGO_TARGET_WIDTH = 420


def _log(msg: str) -> None:
    print(f"[build_assets] {msg}")


# ---------------------------------------------------------------------------
# Motores de rasterizacao SVG -> PNG bytes
# ---------------------------------------------------------------------------
def _render_cairosvg(svg_path: Path, width: int, height: int) -> bytes | None:
    try:
        import cairosvg  # type: ignore
    except Exception:
        return None
    try:
        return cairosvg.svg2png(
            url=str(svg_path), output_width=width, output_height=height
        )
    except Exception as exc:  # pragma: no cover
        _log(f"cairosvg falhou: {exc}")
        return None


def _render_svglib(svg_path: Path, width: int, height: int) -> bytes | None:
    try:
        from reportlab.graphics import renderPM  # type: ignore
        from svglib.svglib import svg2rlg  # type: ignore
    except Exception:
        return None
    try:
        drawing = svg2rlg(str(svg_path))
        if drawing is None:
            return None
        # Escala para o tamanho pedido mantendo a proporcao do viewBox.
        sx = width / float(drawing.width or width)
        sy = height / float(drawing.height or height)
        drawing.width = width
        drawing.height = height
        drawing.scale(sx, sy)
        return renderPM.drawToString(drawing, fmt="PNG")
    except Exception as exc:  # pragma: no cover
        _log(f"svglib falhou: {exc}")
        return None


def _render_cli(svg_path: Path, width: int, height: int) -> bytes | None:
    """Tenta rsvg-convert, resvg ou inkscape (nesta ordem)."""
    rsvg = shutil.which("rsvg-convert")
    if rsvg:
        try:
            out = subprocess.run(
                [rsvg, "-w", str(width), "-h", str(height), str(svg_path)],
                capture_output=True, check=True,
            )
            return out.stdout
        except Exception as exc:  # pragma: no cover
            _log(f"rsvg-convert falhou: {exc}")

    resvg = shutil.which("resvg")
    if resvg:
        try:
            tmp = svg_path.with_suffix(".tmp.png")
            subprocess.run(
                [resvg, "-w", str(width), "-h", str(height),
                 str(svg_path), str(tmp)],
                capture_output=True, check=True,
            )
            data = tmp.read_bytes()
            tmp.unlink(missing_ok=True)
            return data
        except Exception as exc:  # pragma: no cover
            _log(f"resvg falhou: {exc}")

    inkscape = shutil.which("inkscape")
    if inkscape:
        try:
            tmp = svg_path.with_suffix(".tmp.png")
            subprocess.run(
                [inkscape, str(svg_path),
                 "--export-type=png", f"--export-filename={tmp}",
                 f"--export-width={width}", f"--export-height={height}"],
                capture_output=True, check=True,
            )
            data = tmp.read_bytes()
            tmp.unlink(missing_ok=True)
            return data
        except Exception as exc:  # pragma: no cover
            _log(f"inkscape falhou: {exc}")

    return None


def render_png(svg_path: Path, width: int, height: int) -> bytes:
    """Rasteriza um SVG para PNG (bytes), tentando varios motores."""
    for renderer in (_render_cairosvg, _render_svglib, _render_cli):
        data = renderer(svg_path, width, height)
        if data:
            return data
    raise RuntimeError(
        "Nenhum motor de rasterizacao SVG disponivel.\n"
        "Instala um destes:\n"
        "    pip install cairosvg\n"
        "    pip install svglib reportlab\n"
        "ou coloca rsvg-convert / resvg / inkscape no PATH."
    )


# ---------------------------------------------------------------------------
# Geracao dos ficheiros finais
# ---------------------------------------------------------------------------
def _first_existing(paths: list[Path]) -> Path | None:
    for p in paths:
        if p.exists():
            return p
    return None


def build_ico() -> None:
    from PIL import Image

    raster = _first_existing(APP_ICON_RASTER)
    frames = []
    if raster is not None:
        _log(f"Fonte do icone (raster): {raster.name}")
        src = Image.open(raster).convert("RGBA")
        # Garante quadrado (center-crop) antes de redimensionar.
        if src.width != src.height:
            side = min(src.size)
            left = (src.width - side) // 2
            top = (src.height - side) // 2
            src = src.crop((left, top, left + side, top + side))
        for size in ICON_SIZES:
            frames.append(src.resize((size, size), Image.LANCZOS))
    else:
        if not APP_ICON_SVG.exists():
            raise FileNotFoundError(
                f"Nao encontrei nem raster ({', '.join(p.name for p in APP_ICON_RASTER)}) "
                f"nem {APP_ICON_SVG}")
        _log(f"Fonte do icone (vetorial): {APP_ICON_SVG.name}")
        for size in ICON_SIZES:
            png = render_png(APP_ICON_SVG, size, size)
            img = Image.open(io.BytesIO(png)).convert("RGBA")
            if img.size != (size, size):
                img = img.resize((size, size), Image.LANCZOS)
            frames.append(img)

    frames[-1].save(APP_ICO, format="ICO",
                    sizes=[(s, s) for s in ICON_SIZES],
                    append_images=frames[:-1])
    _log(f"Criado {APP_ICO} ({', '.join(f'{s}x{s}' for s in ICON_SIZES)})")


def build_logo() -> None:
    from PIL import Image

    raster = _first_existing(LOGO_RASTER)
    if raster is not None:
        _log(f"Fonte do logo (raster): {raster.name}")
        img = Image.open(raster).convert("RGBA")
        if img.width > LOGO_TARGET_WIDTH:
            th = round(img.height * LOGO_TARGET_WIDTH / img.width)
            img = img.resize((LOGO_TARGET_WIDTH, th), Image.LANCZOS)
        img.save(LOGO_PNG, format="PNG")
        _log(f"Criado {LOGO_PNG} ({img.width}x{img.height})")
        return

    if not LOGO_SVG.exists():
        raise FileNotFoundError(f"Nao encontrei {LOGO_SVG}")
    png = render_png(LOGO_SVG, LOGO_WIDTH, LOGO_HEIGHT)
    img = Image.open(io.BytesIO(png)).convert("RGBA")
    img.save(LOGO_PNG, format="PNG")
    _log(f"Criado {LOGO_PNG} ({LOGO_WIDTH}x{LOGO_HEIGHT})")


def main() -> int:
    ASSETS.mkdir(parents=True, exist_ok=True)
    try:
        build_ico()
        build_logo()
    except Exception as exc:
        _log(f"ERRO: {exc}")
        return 1
    _log("Assets gerados com sucesso.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
