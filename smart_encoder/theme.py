"""
theme.py - Tema escuro / prateado e ergonomia touch.

Aplica uma paleta grafite com tipografia prateada sobre o motor 'clam'
do ttk, com botoes grandes e espacamento confortavel para uso com rato
ou ecra tatil.
"""
from __future__ import annotations

import tkinter as tk
from tkinter import ttk

# Paleta ------------------------------------------------------------------
BG = "#181A1F"          # fundo principal
PANEL = "#20242C"       # superficies / paineis
RAISED = "#2A2F3A"      # campos / elementos elevados
RAISED_2 = "#333945"    # hover
BORDER = "#3A4150"      # bordas discretas

FG = "#E6EAF0"          # texto principal
FG_DIM = "#B4BCC8"      # texto secundario
FG_MUTED = "#8B94A3"    # texto terciario / hints

ACCENT = "#AAB5BF"      # prateado (acento)
ACCENT_HOVER = "#C3CCD6"
ACCENT_TEXT = "#121419" # texto sobre acento

OK = "#5FB37A"
WARN = "#D8A24A"
ERR = "#D56A6A"

FONT = "Segoe UI"


def apply(root: tk.Misc) -> dict:
    """Aplica o tema a 'root' e devolve a paleta num dicionario."""
    style = ttk.Style(root)
    try:
        style.theme_use("clam")
    except tk.TclError:
        pass

    root.configure(bg=BG)
    root.option_add("*Font", (FONT, 11))

    # Frames e labels ----------------------------------------------------
    style.configure("TFrame", background=BG)
    style.configure("Panel.TFrame", background=PANEL)
    style.configure("TLabel", background=BG, foreground=FG, font=(FONT, 11))
    style.configure("Panel.TLabel", background=PANEL, foreground=FG)
    style.configure("Dim.TLabel", background=BG, foreground=FG_DIM,
                    font=(FONT, 10))
    style.configure("PanelDim.TLabel", background=PANEL, foreground=FG_DIM,
                    font=(FONT, 10))
    style.configure("Muted.TLabel", background=BG, foreground=FG_MUTED,
                    font=(FONT, 9))
    style.configure("Header.TLabel", background=BG, foreground=FG,
                    font=(FONT, 15, "bold"))
    style.configure("Sub.TLabel", background=BG, foreground=FG_MUTED,
                    font=(FONT, 10))
    style.configure("OK.TLabel", background=PANEL, foreground=OK,
                    font=(FONT, 10, "bold"))
    style.configure("Warn.TLabel", background=PANEL, foreground=WARN,
                    font=(FONT, 10, "bold"))
    style.configure("Err.TLabel", background=PANEL, foreground=ERR,
                    font=(FONT, 10, "bold"))

    # LabelFrame ---------------------------------------------------------
    style.configure("TLabelframe", background=PANEL, foreground=FG_DIM,
                    bordercolor=BORDER, relief="solid", borderwidth=1)
    style.configure("TLabelframe.Label", background=PANEL, foreground=FG_DIM,
                    font=(FONT, 10, "bold"))

    # Botoes grandes (touch) --------------------------------------------
    style.configure(
        "TButton",
        background=RAISED, foreground=FG,
        bordercolor=BORDER, focuscolor=ACCENT,
        relief="flat", padding=(14, 10), font=(FONT, 11),
    )
    style.map(
        "TButton",
        background=[("active", RAISED_2), ("pressed", RAISED_2),
                    ("disabled", PANEL)],
        foreground=[("disabled", FG_MUTED)],
    )

    style.configure(
        "Big.TButton",
        background=RAISED, foreground=FG,
        relief="flat", padding=(22, 16), font=(FONT, 12, "bold"),
    )
    style.map("Big.TButton",
              background=[("active", RAISED_2), ("pressed", RAISED_2),
                          ("disabled", PANEL)],
              foreground=[("disabled", FG_MUTED)])

    style.configure(
        "Accent.TButton",
        background=ACCENT, foreground=ACCENT_TEXT,
        relief="flat", padding=(22, 16), font=(FONT, 12, "bold"),
    )
    style.map("Accent.TButton",
              background=[("active", ACCENT_HOVER), ("pressed", ACCENT_HOVER),
                          ("disabled", RAISED)],
              foreground=[("disabled", FG_MUTED)])

    style.configure(
        "Danger.TButton",
        background=RAISED, foreground=ERR,
        relief="flat", padding=(18, 12), font=(FONT, 11, "bold"),
    )
    style.map("Danger.TButton",
              background=[("active", "#3A2A2A"), ("pressed", "#3A2A2A")])

    # Entradas e combos --------------------------------------------------
    style.configure(
        "TEntry",
        fieldbackground=RAISED, foreground=FG,
        bordercolor=BORDER, insertcolor=FG, padding=8,
    )
    style.configure(
        "TCombobox",
        fieldbackground=RAISED, background=RAISED, foreground=FG,
        arrowcolor=ACCENT, bordercolor=BORDER, padding=8,
    )
    style.map("TCombobox",
              fieldbackground=[("readonly", RAISED)],
              foreground=[("readonly", FG)],
              selectbackground=[("readonly", RAISED)],
              selectforeground=[("readonly", FG)])
    # Lista pendente do combobox.
    root.option_add("*TCombobox*Listbox.background", RAISED)
    root.option_add("*TCombobox*Listbox.foreground", FG)
    root.option_add("*TCombobox*Listbox.selectBackground", ACCENT)
    root.option_add("*TCombobox*Listbox.selectForeground", ACCENT_TEXT)

    # Notebook (separadores) --------------------------------------------
    style.configure("TNotebook", background=BG, bordercolor=BORDER,
                    tabmargins=(8, 8, 8, 0))
    style.configure(
        "TNotebook.Tab",
        background=PANEL, foreground=FG_DIM,
        padding=(22, 12), font=(FONT, 11, "bold"),
    )
    style.map("TNotebook.Tab",
              background=[("selected", RAISED), ("active", RAISED_2)],
              foreground=[("selected", FG), ("active", FG)])

    # Barra de progresso -------------------------------------------------
    style.configure(
        "Horizontal.TProgressbar",
        background=ACCENT, troughcolor=RAISED,
        bordercolor=RAISED, lightcolor=ACCENT, darkcolor=ACCENT,
        thickness=18,
    )

    # Scrollbars ---------------------------------------------------------
    style.configure("Vertical.TScrollbar",
                    background=RAISED, troughcolor=PANEL,
                    bordercolor=PANEL, arrowcolor=ACCENT)
    style.configure("Horizontal.TScrollbar",
                    background=RAISED, troughcolor=PANEL,
                    bordercolor=PANEL, arrowcolor=ACCENT)

    # Checkbutton / Radiobutton -----------------------------------------
    style.configure("TCheckbutton", background=PANEL, foreground=FG,
                    focuscolor=ACCENT)
    style.map("TCheckbutton",
              background=[("active", PANEL)],
              foreground=[("disabled", FG_MUTED)])

    style.configure("TSeparator", background=BORDER)

    return {
        "BG": BG, "PANEL": PANEL, "RAISED": RAISED, "RAISED_2": RAISED_2,
        "BORDER": BORDER, "FG": FG, "FG_DIM": FG_DIM, "FG_MUTED": FG_MUTED,
        "ACCENT": ACCENT, "ACCENT_HOVER": ACCENT_HOVER,
        "ACCENT_TEXT": ACCENT_TEXT, "OK": OK, "WARN": WARN, "ERR": ERR,
        "FONT": FONT,
    }
