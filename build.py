"""
build.py - Compilacao do Smart Encoder com PyInstaller.

Passos:
  1. Gera os assets (app.ico / logo.png) a partir dos SVG.
  2. Empacota num unico SmartEncoder.exe (--onefile --windowed).

Inclui automaticamente a pasta assets/ e, se existir, a pasta deps/
(ex.: deps/ffmpeg.exe) dentro do executavel.

Uso:
    python build.py
"""
from __future__ import annotations

import os
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent
SEP = os.pathsep  # ';' em Windows, ':' noutros


def _run(cmd: list[str]) -> int:
    print("[build] $ " + " ".join(cmd))
    return subprocess.call(cmd, cwd=str(ROOT))


def build_assets() -> None:
    print("[build] A gerar assets (SVG -> ico/png)...")
    rc = subprocess.call([sys.executable, "scripts/build_assets.py"],
                         cwd=str(ROOT))
    if rc != 0:
        print("[build] AVISO: geracao de assets falhou; "
              "verifica se app.ico/logo.png ja existem.")


def build_exe() -> int:
    icon = ROOT / "assets" / "app.ico"
    cmd = [
        sys.executable, "-m", "PyInstaller",
        "--noconfirm", "--clean",
        "--onefile", "--windowed",
        "--name", "SmartEncoder",
        "--add-data", f"assets{SEP}assets",
        "--collect-all", "tkinterdnd2",
    ]
    if icon.exists():
        cmd += ["--icon", str(icon)]

    deps = ROOT / "deps"
    if deps.is_dir() and any(deps.iterdir()):
        cmd += ["--add-data", f"deps{SEP}deps"]
        print("[build] A incluir a pasta deps/ no executavel.")

    cmd += ["main.py"]
    return _run(cmd)


def main() -> int:
    build_assets()
    rc = build_exe()
    if rc == 0:
        exe = ROOT / "dist" / ("SmartEncoder.exe" if os.name == "nt"
                               else "SmartEncoder")
        print(f"[build] Concluido. Executavel: {exe}")
    else:
        print(f"[build] PyInstaller falhou (codigo {rc}).")
    return rc


if __name__ == "__main__":
    sys.exit(main())
