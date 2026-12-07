"""
widgets.py - Widgets reutilizaveis (consola de log, campos com rotulo).
"""
from __future__ import annotations

import tkinter as tk
from tkinter import ttk
from typing import Optional

from . import theme


class LogConsole(ttk.Frame):
    """Consola de logs em tempo real (apenas leitura) com auto-scroll."""

    def __init__(self, parent: tk.Misc, height: int = 12) -> None:
        super().__init__(parent, style="Panel.TFrame")
        self.rowconfigure(0, weight=1)
        self.columnconfigure(0, weight=1)

        self.text = tk.Text(
            self, height=height, wrap="word",
            bg=theme.RAISED, fg=theme.FG_DIM,
            insertbackground=theme.FG, relief="flat",
            padx=10, pady=8, font=("Consolas", 10),
            borderwidth=0, highlightthickness=0,
        )
        self.text.grid(row=0, column=0, sticky="nsew")

        scroll = ttk.Scrollbar(self, orient="vertical",
                               command=self.text.yview)
        scroll.grid(row=0, column=1, sticky="ns")
        self.text.configure(yscrollcommand=scroll.set)

        # Tags de cor por nivel.
        self.text.tag_configure("ok", foreground=theme.OK)
        self.text.tag_configure("warn", foreground=theme.WARN)
        self.text.tag_configure("err", foreground=theme.ERR)
        self.text.tag_configure("head", foreground=theme.FG,
                                font=("Consolas", 10, "bold"))
        self.text.configure(state="disabled")

    def write(self, msg: str) -> None:
        """Acrescenta uma linha (deve correr na thread principal)."""
        tag = ""
        low = msg.strip().lower()
        if msg.startswith("==") or msg.startswith(">>"):
            tag = "head"
        elif "ok:" in low or low.startswith("ok") or "sucesso" in low:
            tag = "ok"
        elif msg.lstrip().startswith("!") or "falha" in low or "erro" in low:
            tag = "err"
        elif "aviso" in low or "fallback" in low or "nao configurad" in low:
            tag = "warn"
        self.text.configure(state="normal")
        self.text.insert("end", msg + "\n", tag)
        self.text.see("end")
        self.text.configure(state="disabled")

    def clear(self) -> None:
        self.text.configure(state="normal")
        self.text.delete("1.0", "end")
        self.text.configure(state="disabled")


class PathRow(ttk.Frame):
    """Rotulo + Entry + botao 'Procurar' para selecao de caminho."""

    def __init__(self, parent: tk.Misc, label: str, var: tk.StringVar,
                 on_browse, button_text: str = "Procurar...") -> None:
        super().__init__(parent, style="Panel.TFrame")
        self.columnconfigure(1, weight=1)
        ttk.Label(self, text=label, style="Panel.TLabel",
                  width=22, anchor="w").grid(row=0, column=0,
                                             padx=(0, 10), pady=6, sticky="w")
        self.entry = ttk.Entry(self, textvariable=var)
        self.entry.grid(row=0, column=1, sticky="ew", pady=6)
        ttk.Button(self, text=button_text, command=on_browse).grid(
            row=0, column=2, padx=(10, 0), pady=6)
