"""
ui_deps.py - Separador 'Instalador de Dependencias'.

- Deteta ffmpeg / ffprobe (bundle / deps / PATH / caminho manual).
- Instala o FFmpeg automaticamente em Windows via winget.
- Permite escolher ffmpeg.exe manualmente e definir o encoder/CLI Notch.
- Mostra o comando de build do PyInstaller.
- Reverifica o estado em tempo real.
"""
from __future__ import annotations

import os
import queue
import shutil
import threading
import tkinter as tk
from pathlib import Path
from tkinter import filedialog, ttk
from typing import Optional

from . import ffmpeg_tools as ff
from . import theme
from .widgets import LogConsole, PathRow

PYINSTALLER_CMD = (
    "pyinstaller --onefile --windowed --name SmartEncoder "
    "--icon=assets/app.ico "
    "--add-data \"assets;assets\" "
    "--collect-all tkinterdnd2 "
    "main.py"
)


class DepsTab(ttk.Frame):
    def __init__(self, parent: tk.Misc, app) -> None:
        super().__init__(parent, style="TFrame", padding=16)
        self.app = app
        self.cfg = app.config
        self._events: "queue.Queue" = queue.Queue()
        self._busy = False

        self.columnconfigure(0, weight=1)
        self.rowconfigure(4, weight=1)

        self._build_status()
        self._build_ffmpeg_actions()
        self._build_notch()
        self._build_build_cmd()
        self._build_log()

        self.after(100, self._poll_events)
        self.refresh_status()

    # --------------------------------------------------------------- UI
    def _build_status(self) -> None:
        box = ttk.Labelframe(self, text="  Estado das Ferramentas  ",
                             padding=14)
        box.grid(row=0, column=0, sticky="ew", pady=(0, 10))
        box.columnconfigure(1, weight=1)

        ttk.Label(box, text="FFmpeg", style="Panel.TLabel", width=12,
                  anchor="w").grid(row=0, column=0, sticky="w", pady=4)
        self.ffmpeg_status = ttk.Label(box, text="A verificar...",
                                       style="Warn.TLabel")
        self.ffmpeg_status.grid(row=0, column=1, sticky="w", pady=4)

        ttk.Label(box, text="FFprobe", style="Panel.TLabel", width=12,
                  anchor="w").grid(row=1, column=0, sticky="w", pady=4)
        self.ffprobe_status = ttk.Label(box, text="A verificar...",
                                        style="Warn.TLabel")
        self.ffprobe_status.grid(row=1, column=1, sticky="w", pady=4)

        ttk.Label(box, text="Encoder Notch", style="Panel.TLabel", width=12,
                  anchor="w").grid(row=2, column=0, sticky="w", pady=4)
        self.notch_status = ttk.Label(box, text="A verificar...",
                                      style="Warn.TLabel")
        self.notch_status.grid(row=2, column=1, sticky="w", pady=4)

        ttk.Button(box, text="↻  Reverificar",
                   command=self.refresh_status).grid(
            row=0, column=2, rowspan=3, padx=(10, 0), sticky="e")

    def _build_ffmpeg_actions(self) -> None:
        box = ttk.Labelframe(self, text="  FFmpeg  ", padding=14)
        box.grid(row=1, column=0, sticky="ew", pady=(0, 10))
        box.columnconfigure(0, weight=1)

        bar = ttk.Frame(box, style="Panel.TFrame")
        bar.grid(row=0, column=0, sticky="ew")
        self.install_btn = ttk.Button(
            bar, text="⬇  Instalar FFmpeg (winget)",
            style="Big.TButton", command=self._install_ffmpeg)
        self.install_btn.pack(side="left")
        ttk.Button(bar, text="\U0001F4C2  Selecionar ffmpeg.exe...",
                   style="Big.TButton",
                   command=self._pick_ffmpeg).pack(side="left", padx=10)

        self.ffmpeg_path_var = tk.StringVar(value=self.cfg.get("ffmpeg_path"))
        PathRow(box, "Caminho ffmpeg.exe", self.ffmpeg_path_var,
                self._pick_ffmpeg).grid(row=1, column=0, sticky="ew",
                                        pady=(10, 0))

    def _build_notch(self) -> None:
        box = ttk.Labelframe(self, text="  Encoder / CLI NotchLC  ",
                             padding=14)
        box.grid(row=2, column=0, sticky="ew", pady=(0, 10))
        box.columnconfigure(0, weight=1)

        self.notch_exe_var = tk.StringVar(value=self.cfg.get("notch_exe"))
        PathRow(box, "Executavel do encoder", self.notch_exe_var,
                self._pick_notch).grid(row=0, column=0, sticky="ew")

        row = ttk.Frame(box, style="Panel.TFrame")
        row.grid(row=1, column=0, sticky="ew", pady=(6, 0))
        row.columnconfigure(1, weight=1)
        ttk.Label(row, text="Template do comando", style="Panel.TLabel",
                  width=22, anchor="w").grid(row=0, column=0, padx=(0, 10),
                                             sticky="w")
        self.notch_tpl_var = tk.StringVar(
            value=self.cfg.get("notch_cmd_template"))
        ttk.Entry(row, textvariable=self.notch_tpl_var).grid(
            row=0, column=1, sticky="ew")

        ttk.Label(
            box,
            text="Placeholders: {notch} {input} {output} {ffmpeg}. "
                 "Sem encoder definido, usa-se fallback ProRes (sem audio).",
            style="PanelDim.TLabel", wraplength=720, justify="left",
        ).grid(row=2, column=0, sticky="w", pady=(8, 0))

        ttk.Button(box, text="\U0001F4BE  Guardar configuracao",
                   style="Accent.TButton", command=self._save).grid(
            row=3, column=0, sticky="w", pady=(12, 0))

    def _build_build_cmd(self) -> None:
        box = ttk.Labelframe(self, text="  Build PyInstaller  ", padding=14)
        box.grid(row=3, column=0, sticky="ew", pady=(0, 10))
        box.columnconfigure(0, weight=1)

        entry = ttk.Entry(box)
        entry.insert(0, PYINSTALLER_CMD)
        entry.configure(state="readonly")
        entry.grid(row=0, column=0, sticky="ew")
        ttk.Button(box, text="Copiar", command=self._copy_build_cmd).grid(
            row=0, column=1, padx=(10, 0))

    def _build_log(self) -> None:
        self.log = LogConsole(self, height=8)
        self.log.grid(row=4, column=0, sticky="nsew")

    # ----------------------------------------------------------- Acoes
    def _pick_ffmpeg(self) -> None:
        f = filedialog.askopenfilename(
            title="Selecionar ffmpeg.exe",
            filetypes=[("ffmpeg", "ffmpeg.exe ffmpeg"),
                       ("Executaveis", "*.exe"),
                       ("Todos", "*.*")])
        if not f:
            return
        self.ffmpeg_path_var.set(f)
        # Tenta inferir ffprobe na mesma pasta.
        d = Path(f).parent
        for name in ("ffprobe.exe", "ffprobe"):
            if (d / name).is_file():
                self.cfg.set("ffprobe_path", str(d / name))
                break
        self.cfg.set("ffmpeg_path", f)
        self.cfg.save()
        self.refresh_status()

    def _pick_notch(self) -> None:
        f = filedialog.askopenfilename(
            title="Selecionar encoder/CLI NotchLC",
            filetypes=[("Executaveis", "*.exe"), ("Todos", "*.*")])
        if f:
            self.notch_exe_var.set(f)
            self._save()

    def _save(self) -> None:
        self.cfg.update(
            ffmpeg_path=self.ffmpeg_path_var.get().strip(),
            notch_exe=self.notch_exe_var.get().strip(),
            notch_cmd_template=self.notch_tpl_var.get().strip()
            or self.cfg.get("notch_cmd_template"),
        )
        self.cfg.save()
        self.log.write("OK: configuracao guardada.")
        self.refresh_status()

    def _copy_build_cmd(self) -> None:
        try:
            self.clipboard_clear()
            self.clipboard_append(PYINSTALLER_CMD)
            self.log.write("OK: comando de build copiado para a area de "
                           "transferencia.")
        except Exception:
            pass

    def _install_ffmpeg(self) -> None:
        if self._busy:
            return
        winget = shutil.which("winget")
        if not winget:
            self.log.write("! 'winget' nao encontrado neste sistema.")
            self.log.write("  Instala o App Installer da Microsoft Store, ou "
                           "usa 'Selecionar ffmpeg.exe...'.")
            return
        self._busy = True
        self.install_btn.configure(state="disabled")
        self.log.write("== Instalacao do FFmpeg via winget ==")
        cmd = [winget, "install", "--id", "Gyan.FFmpeg", "-e",
               "--accept-source-agreements", "--accept-package-agreements"]
        threading.Thread(target=self._run_install, args=(cmd,),
                         daemon=True).start()

    def _run_install(self, cmd) -> None:
        rc = ff.run_streaming(cmd, self._log_cb)
        if rc == 0:
            self._post(lambda: self.log.write("OK: FFmpeg instalado."))
            self._post(lambda: self.log.write(
                "  Se nao for detetado, reinicia a aplicacao para atualizar "
                "o PATH."))
        else:
            self._post(lambda c=rc: self.log.write(
                f"! Instalacao terminou com codigo {c}."))
        self._post(self._finish_install)

    def _finish_install(self) -> None:
        self._busy = False
        self.install_btn.configure(state="normal")
        self.refresh_status()

    # --------------------------------------------------------- Estado
    def refresh_status(self) -> None:
        self.app.reload_tools()

        if self.app.ffmpeg:
            ver = ff.tool_version(self.app.ffmpeg) or "detetado"
            self._set_status(self.ffmpeg_status, True, ver)
        else:
            self._set_status(self.ffmpeg_status, False, "nao encontrado")

        if self.app.ffprobe:
            self._set_status(self.ffprobe_status, True,
                             f"detetado ({Path(self.app.ffprobe).name})")
        else:
            self._set_status(self.ffprobe_status, None,
                             "opcional - usa ffmpeg para sondagem")

        if self.app.notch_exe and Path(self.app.notch_exe).is_file():
            self._set_status(self.notch_status, True,
                             Path(self.app.notch_exe).name)
        else:
            self._set_status(self.notch_status, None,
                             "nao configurado - usa fallback ProRes")

        state = "Pronto" if self.app.ffmpeg else "FFmpeg em falta"
        self.app.set_status(f"Dependencias: {state}")

    def _set_status(self, label: ttk.Label, ok: Optional[bool],
                    text: str) -> None:
        if ok is True:
            label.configure(text=f"✔  {text}", style="OK.TLabel")
        elif ok is False:
            label.configure(text=f"✖  {text}", style="Err.TLabel")
        else:
            label.configure(text=f"•  {text}", style="Warn.TLabel")

    # ---------------------------------------------------- Eventos -> UI
    def _log_cb(self, msg: str) -> None:
        self._post(lambda m=msg: self.log.write(m))

    def _post(self, fn) -> None:
        self._events.put(fn)

    def _poll_events(self) -> None:
        try:
            while True:
                self._events.get_nowait()()
        except queue.Empty:
            pass
        except Exception:
            pass
        self.after(100, self._poll_events)
