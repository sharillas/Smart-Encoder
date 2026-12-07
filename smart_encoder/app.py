"""
app.py - Janela principal do Smart Encoder.

Monta o cabecalho (logotipo), os separadores (Conversao e Instalador de
Dependencias) e a barra de estado. Resolve as ferramentas externas
(ffmpeg/ffprobe/encoder Notch) a partir da configuracao persistente.
"""
from __future__ import annotations

import tkinter as tk
from tkinter import ttk
from typing import Optional

from . import APP_NAME, APP_VERSION
from . import ffmpeg_tools as ff
from . import theme
from .config import Config
from .paths import resource_path
from .ui_convert import ConvertTab
from .ui_deps import DepsTab


def create_root():
    """
    Cria a janela raiz. Usa TkinterDnD quando disponivel (para
    drag-and-drop); caso contrario, Tk normal.

    Devolve (root, dnd_files) onde dnd_files e a constante DND_FILES
    ou None quando o drag-and-drop nao esta disponivel.
    """
    try:
        from tkinterdnd2 import DND_FILES, TkinterDnD  # type: ignore
        root = TkinterDnD.Tk()
        return root, DND_FILES
    except Exception:
        return tk.Tk(), None


class App:
    def __init__(self, root: tk.Tk, dnd_files) -> None:
        self.root = root
        self.dnd_files = dnd_files
        self.config = Config()

        # Ferramentas resolvidas.
        self.ffmpeg: Optional[str] = None
        self.ffprobe: Optional[str] = None
        self.notch_exe: str = ""
        self.notch_template: str = ""

        self.palette = theme.apply(root)
        self.reload_tools()

        root.title(f"{APP_NAME}  v{APP_VERSION}")
        root.geometry("920x760")
        root.minsize(760, 620)
        self._set_icon()

        self._build()

    # --------------------------------------------------------------- Setup
    def _set_icon(self) -> None:
        try:
            ico = resource_path("assets/app.ico")
            if ico.exists():
                self.root.iconbitmap(default=str(ico))
        except Exception:
            pass

    def _build(self) -> None:
        self.root.columnconfigure(0, weight=1)
        self.root.rowconfigure(1, weight=1)

        self._build_header()

        self.nb = ttk.Notebook(self.root)
        self.nb.grid(row=1, column=0, sticky="nsew", padx=14, pady=(0, 8))

        self.convert_tab = ConvertTab(self.nb, self)
        self.deps_tab = DepsTab(self.nb, self)
        self.nb.add(self.convert_tab, text="  Conversao  ")
        self.nb.add(self.deps_tab, text="  Instalador de Dependencias  ")

        self._build_statusbar()

    def _build_header(self) -> None:
        header = ttk.Frame(self.root, padding=(16, 14, 16, 8))
        header.grid(row=0, column=0, sticky="ew")
        header.columnconfigure(1, weight=1)

        self._logo_img = None
        try:
            logo = resource_path("assets/logo.png")
            if logo.exists():
                img = tk.PhotoImage(file=str(logo))
                # Reduz se for muito grande para o cabecalho.
                while img.width() > 440:
                    img = img.subsample(2, 2)
                self._logo_img = img
                ttk.Label(header, image=img, style="TLabel").grid(
                    row=0, column=0, sticky="w")
        except Exception:
            self._logo_img = None

        if self._logo_img is None:
            ttk.Label(header, text=APP_NAME, style="Header.TLabel").grid(
                row=0, column=0, sticky="w")

        ttk.Label(
            header,
            text="Conversor para NotchLC (.mov sem audio)  +  audio .wav "
                 "separado",
            style="Sub.TLabel",
        ).grid(row=1, column=0, columnspan=2, sticky="w", pady=(6, 0))

    def _build_statusbar(self) -> None:
        bar = ttk.Frame(self.root, style="Panel.TFrame", padding=(14, 8))
        bar.grid(row=2, column=0, sticky="ew")
        bar.columnconfigure(0, weight=1)
        self.status_var = tk.StringVar(value="Pronto.")
        ttk.Label(bar, textvariable=self.status_var,
                  style="PanelDim.TLabel").grid(row=0, column=0, sticky="w")
        ttk.Label(bar, text=f"{APP_NAME} v{APP_VERSION}",
                  style="PanelDim.TLabel").grid(row=0, column=1, sticky="e")

    # ------------------------------------------------------------- Runtime
    def reload_tools(self) -> None:
        """Re-resolve ffmpeg/ffprobe/encoder Notch a partir da config."""
        self.ffmpeg = ff.resolve_tool("ffmpeg", self.config.get("ffmpeg_path"))
        self.ffprobe = ff.resolve_tool("ffprobe",
                                       self.config.get("ffprobe_path"))
        self.notch_exe = self.config.get("notch_exe", "")
        self.notch_template = self.config.get("notch_cmd_template", "")

    def set_status(self, text: str) -> None:
        try:
            self.status_var.set(text)
        except Exception:
            pass


def run() -> None:
    root, dnd_files = create_root()
    App(root, dnd_files)
    root.mainloop()
