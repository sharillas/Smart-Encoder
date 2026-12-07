"""
ui_convert.py - Separador 'Conversao' (fluxo em lote).

- Lista de ficheiros com drag-and-drop de ficheiros e pastas.
- Botoes grandes: Adicionar Videos, Adicionar Pasta, Limpar Lista.
- Opcoes de audio (sample rate / bit depth) e pasta de saida.
- Conversao assincrona em thread, com barra de progresso e logs.
"""
from __future__ import annotations

import os
import queue
import threading
import tkinter as tk
from pathlib import Path
from tkinter import filedialog, ttk
from typing import Optional

from . import ffmpeg_tools as ff
from . import theme
from .config import BIT_DEPTH_LABELS, BIT_DEPTHS, SAMPLE_RATES
from .widgets import LogConsole
from . import VIDEO_EXTS


class ConvertTab(ttk.Frame):
    def __init__(self, parent: tk.Misc, app) -> None:
        super().__init__(parent, style="TFrame", padding=16)
        self.app = app
        self.cfg = app.config

        self._paths: list[str] = []
        self._seen: set[str] = set()
        self._events: "queue.Queue" = queue.Queue()
        self._cancel = threading.Event()
        self._worker: Optional[threading.Thread] = None

        self.columnconfigure(0, weight=1)
        self.columnconfigure(1, weight=1)
        self.rowconfigure(1, weight=1)
        self.rowconfigure(4, weight=1)

        self._build_file_section()
        self._build_options_section()
        self._build_actions_section()
        self._build_log_section()

        self.after(100, self._poll_events)

    # ------------------------------------------------------------------ UI
    def _build_file_section(self) -> None:
        bar = ttk.Frame(self)
        bar.grid(row=0, column=0, columnspan=2, sticky="ew", pady=(0, 10))
        ttk.Button(bar, text="➕  Adicionar Videos", style="Big.TButton",
                   command=self._add_files).pack(side="left")
        ttk.Button(bar, text="\U0001F4C1  Adicionar Pasta", style="Big.TButton",
                   command=self._add_folder).pack(side="left", padx=10)
        ttk.Button(bar, text="\U0001F5D1  Limpar Lista", style="Big.TButton",
                   command=self._clear).pack(side="left")
        self.count_lbl = ttk.Label(bar, text="0 ficheiros", style="Dim.TLabel")
        self.count_lbl.pack(side="right", padx=4)

        wrap = ttk.Frame(self, style="Panel.TFrame", padding=2)
        wrap.grid(row=1, column=0, columnspan=2, sticky="nsew")
        wrap.rowconfigure(0, weight=1)
        wrap.columnconfigure(0, weight=1)

        self.listbox = tk.Listbox(
            wrap, activestyle="none",
            bg=theme.RAISED, fg=theme.FG,
            selectbackground=theme.ACCENT, selectforeground=theme.ACCENT_TEXT,
            relief="flat", highlightthickness=2,
            highlightbackground=theme.BORDER, highlightcolor=theme.BORDER,
            font=(theme.FONT, 10), borderwidth=0,
        )
        self.listbox.grid(row=0, column=0, sticky="nsew")
        sb = ttk.Scrollbar(wrap, orient="vertical",
                           command=self.listbox.yview)
        sb.grid(row=0, column=1, sticky="ns")
        self.listbox.configure(yscrollcommand=sb.set)

        self.hint = ttk.Label(
            self,
            text="Arrasta e larga ficheiros de video ou pastas aqui",
            style="Muted.TLabel",
        )
        self.hint.grid(row=2, column=0, columnspan=2, sticky="w", pady=(4, 10))

        self._setup_dnd()

    def _build_options_section(self) -> None:
        box = ttk.Labelframe(self, text="  Opcoes  ", padding=14)
        box.grid(row=3, column=0, columnspan=2, sticky="ew", pady=(0, 10))
        for c in (1, 3):
            box.columnconfigure(c, weight=1)

        # Sample rate.
        ttk.Label(box, text="Sample Rate (Hz)", style="Panel.TLabel").grid(
            row=0, column=0, sticky="w", padx=(0, 8), pady=6)
        self.sr_var = tk.StringVar(value=self.cfg.get("sample_rate"))
        ttk.Combobox(box, textvariable=self.sr_var, values=SAMPLE_RATES,
                     state="readonly", width=12).grid(
            row=0, column=1, sticky="w", pady=6)

        # Bit depth.
        ttk.Label(box, text="Bit Depth", style="Panel.TLabel").grid(
            row=0, column=2, sticky="w", padx=(20, 8), pady=6)
        self.bd_var = tk.StringVar(
            value=BIT_DEPTH_LABELS.get(self.cfg.get("bit_depth"),
                                       self.cfg.get("bit_depth")))
        ttk.Combobox(box, textvariable=self.bd_var,
                     values=[BIT_DEPTH_LABELS[b] for b in BIT_DEPTHS],
                     state="readonly", width=20).grid(
            row=0, column=3, sticky="w", pady=6)

        # Pasta de saida.
        ttk.Label(box, text="Pasta de Saida", style="Panel.TLabel").grid(
            row=1, column=0, sticky="w", padx=(0, 8), pady=6)
        self.out_var = tk.StringVar(value=self.cfg.get("output_dir"))
        ttk.Entry(box, textvariable=self.out_var).grid(
            row=1, column=1, columnspan=2, sticky="ew", pady=6, padx=(0, 10))
        ttk.Button(box, text="Escolher...",
                   command=self._pick_output).grid(row=1, column=3,
                                                   sticky="w", pady=6)

    def _build_actions_section(self) -> None:
        bar = ttk.Frame(self)
        bar.grid(row=4, column=0, columnspan=2, sticky="new", pady=(0, 10))
        self.start_btn = ttk.Button(bar, text="▶  Converter",
                                    style="Accent.TButton",
                                    command=self._start)
        self.start_btn.pack(side="left")
        self.cancel_btn = ttk.Button(bar, text="■  Cancelar",
                                     style="Danger.TButton",
                                     command=self._request_cancel,
                                     state="disabled")
        self.cancel_btn.pack(side="left", padx=10)

        self.progress = ttk.Progressbar(bar, mode="determinate",
                                        style="Horizontal.TProgressbar")
        self.progress.pack(side="left", fill="x", expand=True, padx=10)
        self.prog_lbl = ttk.Label(bar, text="", style="Dim.TLabel")
        self.prog_lbl.pack(side="right")

    def _build_log_section(self) -> None:
        self.log = LogConsole(self, height=10)
        self.log.grid(row=5, column=0, columnspan=2, sticky="nsew")
        self.rowconfigure(5, weight=2)

    # ---------------------------------------------------------------- DnD
    def _setup_dnd(self) -> None:
        dnd_files = getattr(self.app, "dnd_files", None)
        if not dnd_files:
            return
        try:
            for w in (self.listbox, self):
                w.drop_target_register(dnd_files)
                w.dnd_bind("<<Drop>>", self._on_drop)
            self.listbox.dnd_bind("<<DropEnter>>", self._on_drop_enter)
            self.listbox.dnd_bind("<<DropLeave>>", self._on_drop_leave)
        except Exception:
            pass

    def _on_drop_enter(self, _event):
        self.listbox.configure(highlightbackground=theme.ACCENT,
                               highlightcolor=theme.ACCENT)
        return _event.action if hasattr(_event, "action") else None

    def _on_drop_leave(self, _event):
        self.listbox.configure(highlightbackground=theme.BORDER,
                               highlightcolor=theme.BORDER)

    def _on_drop(self, event):
        self._on_drop_leave(event)
        try:
            items = self.listbox.tk.splitlist(event.data)
        except Exception:
            items = event.data.split()
        self._ingest(items)

    # -------------------------------------------------------------- Files
    def _add_files(self) -> None:
        exts = " ".join(f"*{e}" for e in sorted(VIDEO_EXTS))
        init = self.cfg.get("last_input_dir") or str(Path.home())
        files = filedialog.askopenfilenames(
            title="Adicionar videos",
            initialdir=init,
            filetypes=[("Videos", exts), ("Todos os ficheiros", "*.*")],
        )
        if files:
            self.cfg.set("last_input_dir", str(Path(files[0]).parent))
            self._ingest(files)

    def _add_folder(self) -> None:
        init = self.cfg.get("last_input_dir") or str(Path.home())
        folder = filedialog.askdirectory(title="Adicionar pasta",
                                         initialdir=init)
        if folder:
            self.cfg.set("last_input_dir", folder)
            self._ingest([folder])

    def _ingest(self, items) -> None:
        added = 0
        for raw in items:
            p = Path(str(raw).strip().strip("{}"))
            if p.is_dir():
                for root, _dirs, files in os.walk(p):
                    for name in sorted(files):
                        fp = Path(root) / name
                        if fp.suffix.lower() in VIDEO_EXTS:
                            added += self._add_one(fp)
            elif p.is_file() and p.suffix.lower() in VIDEO_EXTS:
                added += self._add_one(p)
        if added:
            self._refresh_count()

    def _add_one(self, path: Path) -> int:
        key = os.path.normcase(str(path.resolve()))
        if key in self._seen:
            return 0
        self._seen.add(key)
        self._paths.append(str(path))
        self.listbox.insert("end", f"  {path.name}      —  {path.parent}")
        return 1

    def _clear(self) -> None:
        self._paths.clear()
        self._seen.clear()
        self.listbox.delete(0, "end")
        self._refresh_count()

    def _refresh_count(self) -> None:
        n = len(self._paths)
        self.count_lbl.configure(
            text=f"{n} ficheiro{'s' if n != 1 else ''}")

    def _pick_output(self) -> None:
        folder = filedialog.askdirectory(title="Pasta de saida")
        if folder:
            self.out_var.set(folder)

    # ----------------------------------------------------------- Conversao
    def _resolve_bit_depth(self) -> str:
        label = self.bd_var.get()
        for code, lbl in BIT_DEPTH_LABELS.items():
            if lbl == label:
                return code
        return label  # ja e um codigo

    def _start(self) -> None:
        if self._worker and self._worker.is_alive():
            return
        if not self._paths:
            self.log.write("! Lista vazia. Adiciona ficheiros primeiro.")
            return

        self.app.reload_tools()
        if not self.app.ffmpeg:
            self.log.write("! FFmpeg nao encontrado.")
            self.log.write("  Vai ao separador 'Instalador de Dependencias' "
                           "para instalar/configurar.")
            return

        out_dir = self.out_var.get().strip()
        if not out_dir:
            base = Path(self._paths[0]).parent / "SmartEncoder_out"
            out_dir = str(base)
            self.out_var.set(out_dir)
        try:
            Path(out_dir).mkdir(parents=True, exist_ok=True)
        except Exception as exc:
            self.log.write(f"! Nao foi possivel criar a pasta de saida: {exc}")
            return

        # Persiste opcoes.
        sr = self.sr_var.get()
        bd = self._resolve_bit_depth()
        self.cfg.update(sample_rate=sr, bit_depth=bd, output_dir=out_dir)
        self.cfg.save()

        self._cancel.clear()
        self._set_running(True)
        self.log.clear()
        self.log.write(f"== Inicio da conversao: {len(self._paths)} ficheiro(s) ==")

        params = dict(
            paths=list(self._paths), out_dir=out_dir,
            sample_rate=sr, bit_depth=bd,
            ffmpeg=self.app.ffmpeg, ffprobe=self.app.ffprobe,
            notch_exe=self.app.notch_exe,
            notch_template=self.app.notch_template,
        )
        self._worker = threading.Thread(target=self._run_batch,
                                        kwargs=params, daemon=True)
        self._worker.start()

    def _request_cancel(self) -> None:
        self._cancel.set()
        self.cancel_btn.configure(state="disabled")
        self._post(lambda: self.log.write("! A cancelar apos o ficheiro atual..."))

    # Executa na thread secundaria.
    def _run_batch(self, paths, out_dir, sample_rate, bit_depth,
                   ffmpeg, ffprobe, notch_exe, notch_template) -> None:
        total = len(paths)
        ok_count = 0
        for idx, src in enumerate(paths, start=1):
            if self._cancel.is_set():
                break
            name = Path(src).name
            base = Path(src).stem
            self._post_progress(idx - 1, total, name)
            self._post(lambda n=name, i=idx: self.log.write(
                f">> [{i}/{total}] {n}"))

            out_wav = str(Path(out_dir) / f"{base}.wav")
            out_mov = str(Path(out_dir) / f"{base}_notch.mov")

            snd = ff.has_audio(ffprobe, ffmpeg, src)
            dur = ff.probe_duration(ffprobe, ffmpeg, src)

            audio_ok = ff.extract_audio(
                ffmpeg, src, out_wav, sample_rate, bit_depth,
                snd, dur, self._log_cb, self._cancel)
            if self._cancel.is_set():
                break
            video_ok = ff.encode_video(
                ffmpeg, src, out_mov, notch_exe, notch_template,
                self._log_cb, self._cancel)

            if audio_ok and video_ok:
                ok_count += 1
            self._post_progress(idx, total, name)

        done_total = total
        self._post(lambda c=ok_count, t=done_total: self.log.write(
            f"== Concluido: {c}/{t} ficheiro(s) com sucesso =="))
        self._post(lambda: self._set_running(False))
        cancelled = self._cancel.is_set()
        self._post(lambda cc=cancelled: self.app.set_status(
            "Conversao cancelada." if cc else "Conversao concluida."))

    # ------------------------------------------------------ Eventos -> UI
    def _log_cb(self, msg: str) -> None:
        self._post(lambda m=msg: self.log.write(m))

    def _post(self, fn) -> None:
        self._events.put(fn)

    def _post_progress(self, done: int, total: int, name: str) -> None:
        def upd():
            self.progress.configure(maximum=max(total, 1), value=done)
            self.prog_lbl.configure(text=f"{done}/{total}")
            self.app.set_status(f"A processar {name} ({done}/{total})")
        self._events.put(upd)

    def _poll_events(self) -> None:
        try:
            while True:
                fn = self._events.get_nowait()
                try:
                    fn()
                except Exception:
                    pass
        except queue.Empty:
            pass
        self.after(100, self._poll_events)

    def _set_running(self, running: bool) -> None:
        self.start_btn.configure(state="disabled" if running else "normal")
        self.cancel_btn.configure(state="normal" if running else "disabled")

    def on_tools_changed(self) -> None:
        """Chamado quando as ferramentas sao reconfiguradas noutro separador."""
        pass
