"""
ffmpeg_tools.py - Deteccao do FFmpeg e operacoes de conversao.

Responsabilidades:
  - Localizar ffmpeg / ffprobe (config -> bundled -> deps -> PATH).
  - Sondar duracao e existencia de faixa de audio.
  - Extrair audio para .wav (ou gerar silencio com a mesma duracao).
  - Codificar video sem audio para NotchLC (.mov) via CLI configurada,
    com fallback seguro em ffmpeg quando o encoder Notch nao esta definido.

Todas as chamadas de subprocesso correm sem abrir janela de consola em
Windows e transmitem o output linha a linha para um callback de log.
"""
from __future__ import annotations

import os
import re
import shlex
import shutil
import subprocess
import sys
import threading
from pathlib import Path
from typing import Callable, Optional

from .paths import deps_dir_candidates

LogCb = Callable[[str], None]

# Flag para esconder a janela de consola em Windows.
_CREATE_NO_WINDOW = 0x08000000 if os.name == "nt" else 0


def _startupinfo():
    if os.name == "nt":
        si = subprocess.STARTUPINFO()
        si.dwFlags |= subprocess.STARTF_USESHOWWINDOW
        si.wShowWindow = 0  # SW_HIDE
        return si
    return None


def _exe_names(stem: str) -> list[str]:
    return [f"{stem}.exe", stem] if os.name == "nt" else [stem]


# ---------------------------------------------------------------------------
# Deteccao de binarios
# ---------------------------------------------------------------------------
def resolve_tool(stem: str, override: str = "") -> Optional[str]:
    """
    Resolve o caminho de uma ferramenta ('ffmpeg' ou 'ffprobe').

    Ordem: caminho manual (override) -> pastas de deps/bundle -> PATH.
    Devolve o caminho absoluto ou None.
    """
    # 1) Override manual da config.
    if override:
        p = Path(override)
        if p.is_file():
            return str(p)

    # 2) Pastas de dependencias (bundle _MEIPASS/deps, exe/deps, exe/).
    for base in deps_dir_candidates():
        for name in _exe_names(stem):
            cand = base / name
            if cand.is_file():
                return str(cand)

    # 3) PATH do sistema.
    found = shutil.which(stem)
    if found:
        return found
    return None


def tool_version(path: str) -> Optional[str]:
    """Primeira linha de '<tool> -version', ou None se falhar."""
    try:
        out = subprocess.run(
            [path, "-version"],
            capture_output=True, text=True,
            startupinfo=_startupinfo(),
            creationflags=_CREATE_NO_WINDOW,
            timeout=15,
        )
        line = (out.stdout or out.stderr).splitlines()
        return line[0].strip() if line else None
    except Exception:
        return None


# ---------------------------------------------------------------------------
# Execucao de comandos com streaming de log
# ---------------------------------------------------------------------------
def run_streaming(
    cmd: list[str],
    log: LogCb,
    cancel: Optional[threading.Event] = None,
) -> int:
    """
    Corre um comando transmitindo stderr/stdout linha a linha para 'log'.
    Devolve o codigo de saida (ou -1 se cancelado / erro de arranque).
    """
    log("  $ " + " ".join(_quote(c) for c in cmd))
    try:
        proc = subprocess.Popen(
            cmd,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            universal_newlines=True,
            encoding="utf-8",
            errors="replace",
            bufsize=1,
            startupinfo=_startupinfo(),
            creationflags=_CREATE_NO_WINDOW,
        )
    except FileNotFoundError:
        log(f"  ! Executavel nao encontrado: {cmd[0]}")
        return -1
    except Exception as exc:
        log(f"  ! Falha ao iniciar processo: {exc}")
        return -1

    assert proc.stdout is not None
    try:
        for line in proc.stdout:
            if cancel is not None and cancel.is_set():
                proc.terminate()
                log("  ! Cancelado pelo utilizador.")
                try:
                    proc.wait(timeout=5)
                except Exception:
                    proc.kill()
                return -1
            line = line.rstrip()
            if line:
                log("    " + line)
    finally:
        proc.stdout.close()
    return proc.wait()


def _quote(s: str) -> str:
    return f'"{s}"' if " " in s else s


# ---------------------------------------------------------------------------
# Sondagem (probe)
# ---------------------------------------------------------------------------
def probe_duration(ffprobe: Optional[str], ffmpeg: Optional[str],
                   src: str) -> Optional[float]:
    """Duracao do media em segundos, ou None."""
    if ffprobe:
        try:
            out = subprocess.run(
                [ffprobe, "-v", "error", "-show_entries",
                 "format=duration", "-of",
                 "default=noprint_wrappers=1:nokey=1", src],
                capture_output=True, text=True,
                startupinfo=_startupinfo(),
                creationflags=_CREATE_NO_WINDOW, timeout=30,
            )
            val = out.stdout.strip()
            if val and val != "N/A":
                return float(val)
        except Exception:
            pass
    # Fallback: parse de 'Duration:' do ffmpeg -i.
    if ffmpeg:
        try:
            out = subprocess.run(
                [ffmpeg, "-i", src],
                capture_output=True, text=True,
                startupinfo=_startupinfo(),
                creationflags=_CREATE_NO_WINDOW, timeout=30,
            )
            m = re.search(r"Duration:\s*(\d+):(\d+):(\d+\.\d+)",
                          out.stderr or "")
            if m:
                h, mnt, s = int(m.group(1)), int(m.group(2)), float(m.group(3))
                return h * 3600 + mnt * 60 + s
        except Exception:
            pass
    return None


def has_audio(ffprobe: Optional[str], ffmpeg: Optional[str],
              src: str) -> bool:
    """True se o ficheiro tiver pelo menos uma faixa de audio."""
    if ffprobe:
        try:
            out = subprocess.run(
                [ffprobe, "-v", "error", "-select_streams", "a",
                 "-show_entries", "stream=index", "-of", "csv=p=0", src],
                capture_output=True, text=True,
                startupinfo=_startupinfo(),
                creationflags=_CREATE_NO_WINDOW, timeout=30,
            )
            return bool(out.stdout.strip())
        except Exception:
            pass
    if ffmpeg:
        try:
            out = subprocess.run(
                [ffmpeg, "-i", src],
                capture_output=True, text=True,
                startupinfo=_startupinfo(),
                creationflags=_CREATE_NO_WINDOW, timeout=30,
            )
            return bool(re.search(r"Stream #.*Audio:", out.stderr or ""))
        except Exception:
            pass
    return False


# ---------------------------------------------------------------------------
# Extracao de audio
# ---------------------------------------------------------------------------
def extract_audio(
    ffmpeg: str,
    src: str,
    out_wav: str,
    sample_rate: str,
    bit_depth: str,
    src_has_audio: bool,
    duration: Optional[float],
    log: LogCb,
    cancel: Optional[threading.Event] = None,
) -> bool:
    """
    Extrai a faixa de audio para .wav. Se o video nao tiver audio, gera
    um .wav em silencio com a mesma duracao. Devolve True em sucesso.
    """
    Path(out_wav).parent.mkdir(parents=True, exist_ok=True)

    if src_has_audio:
        log(f"  Audio -> {Path(out_wav).name} ({bit_depth} @ {sample_rate} Hz)")
        cmd = [
            ffmpeg, "-y", "-i", src,
            "-vn", "-acodec", bit_depth, "-ar", sample_rate,
            out_wav,
        ]
    else:
        log(f"  Sem audio -> gera silencio ({bit_depth} @ {sample_rate} Hz)")
        if duration is None or duration <= 0:
            log("  ! Duracao desconhecida; usa 1s de silencio por seguranca.")
            duration = 1.0
        cmd = [
            ffmpeg, "-y",
            "-f", "lavfi",
            "-i", f"anullsrc=channel_layout=stereo:sample_rate={sample_rate}",
            "-t", f"{duration:.3f}",
            "-acodec", bit_depth, "-ar", sample_rate,
            out_wav,
        ]

    rc = run_streaming(cmd, log, cancel)
    if rc == 0:
        log(f"  OK: {Path(out_wav).name}")
        return True
    log(f"  ! Falha na extracao de audio (codigo {rc}).")
    return False


# ---------------------------------------------------------------------------
# Codificacao de video (NotchLC)
# ---------------------------------------------------------------------------
def encode_video(
    ffmpeg: str,
    src: str,
    out_mov: str,
    notch_exe: str,
    notch_template: str,
    log: LogCb,
    cancel: Optional[threading.Event] = None,
) -> bool:
    """
    Produz <base>_notch.mov SEM audio.

    - Se um encoder/CLI Notch estiver configurado, corre o template
      (placeholders {notch} {input} {output} {ffmpeg}).
    - Caso contrario, usa um fallback seguro em ffmpeg (ProRes, sem audio)
      e avisa claramente que NAO e NotchLC real.
    """
    Path(out_mov).parent.mkdir(parents=True, exist_ok=True)

    if notch_exe and Path(notch_exe).is_file():
        log(f"  Video (NotchLC) -> {Path(out_mov).name}")
        try:
            cmd_str = notch_template.format(
                notch=notch_exe, input=src, output=out_mov, ffmpeg=ffmpeg,
            )
        except Exception as exc:
            log(f"  ! Template do comando Notch invalido: {exc}")
            return False
        cmd = shlex.split(cmd_str, posix=(os.name != "nt"))
        rc = run_streaming(cmd, log, cancel)
        if rc == 0 and Path(out_mov).exists():
            log(f"  OK: {Path(out_mov).name}")
            return True
        log(f"  ! Encoder Notch falhou (codigo {rc}). Ver mensagens acima.")
        return False

    # -------- Fallback seguro (sem encoder Notch configurado) --------
    log("  ! Encoder NotchLC nao configurado.")
    log("    Fallback: gera .mov SEM audio em ProRes (NAO e NotchLC).")
    log("    Configura o encoder no separador 'Instalador de Dependencias'.")
    cmd = [
        ffmpeg, "-y", "-i", src,
        "-an",                       # garante saida SEM audio
        "-c:v", "prores_ks", "-profile:v", "3",
        "-pix_fmt", "yuv422p10le",
        out_mov,
    ]
    rc = run_streaming(cmd, log, cancel)
    if rc == 0 and Path(out_mov).exists():
        log(f"  OK (fallback ProRes, sem audio): {Path(out_mov).name}")
        return True
    log(f"  ! Falha na codificacao de video (codigo {rc}).")
    return False
