"""
paths.py - Resolucao de caminhos de recursos e de dependencias.

Funciona tanto a correr a partir do codigo-fonte como empacotado com
PyInstaller (--onefile / --onedir), onde os recursos sao extraidos para
sys._MEIPASS.
"""
from __future__ import annotations

import os
import sys
from pathlib import Path


def is_frozen() -> bool:
    """True quando a correr dentro de um executavel PyInstaller."""
    return getattr(sys, "frozen", False)


def resource_path(relative: str) -> Path:
    """
    Caminho de um recurso incluido na aplicacao (ex.: 'assets/logo.png').

    - Empacotado: procura em sys._MEIPASS (recursos --add-data).
    - Codigo-fonte: procura na raiz do projeto (pasta-mae de /smart_encoder).
    """
    rel = Path(relative)
    if is_frozen():
        base = Path(getattr(sys, "_MEIPASS", Path(sys.executable).parent))
        candidate = base / rel
        if candidate.exists():
            return candidate
        # Fallback: ao lado do executavel.
        return Path(sys.executable).parent / rel
    # Codigo-fonte: raiz = pasta-mae deste ficheiro.
    return Path(__file__).resolve().parent.parent / rel


def app_dir() -> Path:
    """Pasta onde o executavel (ou o projeto) reside."""
    if is_frozen():
        return Path(sys.executable).resolve().parent
    return Path(__file__).resolve().parent.parent


def deps_dir_candidates() -> list[Path]:
    """
    Locais onde podem estar binarios de dependencias (ex.: ffmpeg.exe),
    por ordem de prioridade.
    """
    candidates: list[Path] = []
    if is_frozen():
        meipass = getattr(sys, "_MEIPASS", None)
        if meipass:
            candidates.append(Path(meipass) / "deps")
    candidates.append(app_dir() / "deps")
    candidates.append(app_dir())
    return candidates
