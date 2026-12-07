"""
config.py - Configuracao persistente do Smart Encoder.

Guardada em %APPDATA%\\SmartEncoder\\config.json (Windows) ou
~/.config/SmartEncoder/config.json (outros SO), para sobreviver a
reinstalacoes da aplicacao.
"""
from __future__ import annotations

import json
import os
from pathlib import Path

DEFAULTS: dict = {
    # Caminhos de ferramentas (vazios = deteccao automatica).
    "ffmpeg_path": "",
    "ffprobe_path": "",
    # NotchLC: caminho do encoder/CLI e template de argumentos.
    "notch_exe": "",
    "notch_cmd_template": '"{notch}" -i "{input}" -o "{output}"',
    # Conversao.
    "output_dir": "",
    "sample_rate": "48000",         # 48000 | 44100 | 96000
    "bit_depth": "pcm_s24le",       # pcm_s16le | pcm_s24le | pcm_s32le
    "last_input_dir": "",
}

SAMPLE_RATES = ["48000", "44100", "96000"]
BIT_DEPTHS = ["pcm_s16le", "pcm_s24le", "pcm_s32le"]
BIT_DEPTH_LABELS = {
    "pcm_s16le": "16-bit (pcm_s16le)",
    "pcm_s24le": "24-bit (pcm_s24le)",
    "pcm_s32le": "32-bit (pcm_s32le)",
}


def config_dir() -> Path:
    base = os.environ.get("APPDATA")
    if base:
        d = Path(base) / "SmartEncoder"
    else:
        d = Path.home() / ".config" / "SmartEncoder"
    d.mkdir(parents=True, exist_ok=True)
    return d


def config_file() -> Path:
    return config_dir() / "config.json"


class Config:
    """Wrapper simples sobre um dicionario persistido em JSON."""

    def __init__(self) -> None:
        self._data: dict = dict(DEFAULTS)
        self.load()

    def load(self) -> None:
        path = config_file()
        if path.exists():
            try:
                raw = json.loads(path.read_text(encoding="utf-8"))
                if isinstance(raw, dict):
                    for key in DEFAULTS:
                        if key in raw:
                            self._data[key] = raw[key]
            except Exception:
                # Config corrompida: mantem defaults.
                pass

    def save(self) -> None:
        try:
            config_file().write_text(
                json.dumps(self._data, indent=2, ensure_ascii=False),
                encoding="utf-8",
            )
        except Exception:
            pass

    def get(self, key: str, default=None):
        return self._data.get(key, DEFAULTS.get(key, default))

    def set(self, key: str, value) -> None:
        self._data[key] = value

    def update(self, **kwargs) -> None:
        self._data.update(kwargs)

    def as_dict(self) -> dict:
        return dict(self._data)
