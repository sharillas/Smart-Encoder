# Smart Encoder

Aplicação Windows para converter vídeos de **qualquer formato/codec** para
**NotchLC** (`.mov` sem áudio) e extrair **sempre** a faixa de áudio para um
ficheiro **`.wav`** separado.

Interface moderna em tema escuro/prateado, com botões grandes pensados para
rato ou **ecrã tátil** (estúdio/regie), **drag-and-drop** de ficheiros e
pastas, conversão **em lote** assíncrona, barra de progresso e consola de
logs em tempo real.

Para cada vídeo de entrada são gerados:

- `<nome_base>.wav` — áudio extraído (ou silêncio com a mesma duração se o
  vídeo não tiver áudio);
- `<nome_base>_notch.mov` — vídeo **sem áudio** para NotchLC.

---

## Capturas de ecrã

| Conversão | Instalador de Dependências |
|-----------|----------------------------|
| ![Separador Conversão](assets/screenshots/01_conversao.png) | ![Separador Instalador de Dependências](assets/screenshots/02_dependencias.png) |

---

## Estrutura do projeto

```
Smart Encoder/
├── main.py                     # ponto de entrada
├── smart_encoder/              # pacote da aplicação
│   ├── __init__.py             # constantes (nome, versão, extensões)
│   ├── paths.py                # resolução de recursos (PyInstaller)
│   ├── config.py               # configuração persistente (%APPDATA%)
│   ├── theme.py                # tema escuro/prateado (ttk)
│   ├── widgets.py              # consola de logs e campos reutilizáveis
│   ├── ffmpeg_tools.py         # deteção do FFmpeg + conversões
│   ├── ui_convert.py           # separador "Conversão"
│   ├── ui_deps.py              # separador "Instalador de Dependências"
│   └── app.py                  # janela principal
├── assets/
│   ├── app_icon.svg            # ícone vetorial (fonte)
│   ├── logo_horizontal.svg     # logótipo vetorial (fonte)
│   ├── app.ico                 # gerado (16/32/48/256)
│   └── logo.png                # gerado (UI)
├── scripts/
│   └── build_assets.py         # SVG -> ICO/PNG
├── build.py                    # build PyInstaller
├── build.bat                   # build (Windows, 1 clique)
├── installer.iss               # instalador Inno Setup
├── requirements.txt
└── README.md
```

---

## 1. Requisitos

- **Windows 10/11 (x64)**
- **Python 3.9+** (para desenvolvimento/compilação) — <https://www.python.org>
- **FFmpeg** — instalável a partir da própria app (separador *Instalador de
  Dependências*), por `winget`, ou colocado em `deps\ffmpeg.exe`.
- **Encoder/CLI NotchLC** — opcional; ver secção 6.
- **Inno Setup 6.x** (para gerar o instalador) — <https://jrsoftware.org/isinfo.php>

Instalar as dependências Python:

```bat
python -m pip install -r requirements.txt
```

---

## 2. Executar a partir do código-fonte

```bat
python main.py
```

Se `tkinterdnd2` estiver instalado, o arrastar-e-largar fica ativo; caso
contrário a app funciona na mesma pelos botões.

---

## 3. Gerar os assets (SVG → `.ico` / `.png`)

Os ficheiros `assets/app.ico` e `assets/logo.png` já vêm gerados, mas podem
ser recriados a partir dos SVG a qualquer momento:

```bat
python scripts/build_assets.py
```

O script tenta vários motores de rasterização por ordem: **cairosvg** →
**svglib + reportlab** (puro Python, recomendado em Windows) → CLI externa
(`rsvg-convert` / `resvg` / `inkscape`). Precisa sempre de **Pillow** para
montar o `.ico` multi-resolução.

---

## 4. Compilar o executável (PyInstaller)

Opção simples (Windows):

```bat
build.bat
```

Ou manualmente:

```bat
python build.py
```

Isto gera os assets e empacota tudo num único **`dist\SmartEncoder.exe`**
(`--onefile --windowed`), com o ícone próprio e a pasta `assets` incluída.
Se existir uma pasta `deps\` (ex.: `deps\ffmpeg.exe`), é incluída no
executável automaticamente.

Comando PyInstaller equivalente:

```bat
pyinstaller --onefile --windowed --name SmartEncoder ^
  --icon=assets/app.ico ^
  --add-data "assets;assets" ^
  --collect-all tkinterdnd2 ^
  main.py
```

---

## 5. Criar o instalador (Inno Setup)

1. Compilar primeiro o `dist\SmartEncoder.exe` (secção 4).
2. Abrir **`installer.iss`** no Inno Setup Compiler e carregar em **Build**
   (ou `ISCC.exe installer.iss`).
3. O instalador final fica em `installer_output\SmartEncoder-Setup-1.0.0.exe`.

O instalador cria atalhos no **Menu Iniciar** e, opcionalmente, no **Ambiente
de Trabalho**, e tem uma tarefa opcional para instalar o FFmpeg via `winget`
(silenciosa, não aborta se já existir ou não houver internet). Para incluir
binários próprios no instalador, coloca-os em `deps\` antes de compilar.

---

## 6. Encoder NotchLC

O FFmpeg **não codifica NotchLC** nativamente. No separador *Instalador de
Dependências* define:

- **Executável do encoder** — o `.exe` da ferramenta/CLI NotchLC instalada;
- **Template do comando** — com os placeholders `{notch}`, `{input}`,
  `{output}` e `{ffmpeg}`. Por omissão:
  `"{notch}" -i "{input}" -o "{output}"`.

Sem encoder configurado, a app usa um **fallback seguro** em ffmpeg que
produz um `.mov` **sem áudio** em ProRes (claramente identificado nos logs
como *não sendo* NotchLC real), para o fluxo continuar a funcionar.

---

## 7. Utilização

1. Separador **Conversão**: arrasta vídeos ou pastas para a lista (ou usa os
   botões *Adicionar Vídeos* / *Adicionar Pasta*).
2. Escolhe a pasta de saída (criada automaticamente se não existir) e as
   opções de áudio (*Sample Rate* e *Bit Depth*).
3. Carrega em **Converter**. Acompanha o progresso e os logs; podes
   **Cancelar** a qualquer momento.

A configuração (caminhos do FFmpeg/Notch, opções de áudio) é guardada em
`%APPDATA%\SmartEncoder\config.json`.
