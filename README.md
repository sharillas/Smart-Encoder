<p align="center">
  <img src="assets/logo.png" alt="Smart Encoder" height="90">
</p>

<p align="center">
  <img src="https://img.shields.io/badge/C%2B%2B-17-00599C?logo=cplusplus&logoColor=white" alt="C++17">
  <img src="https://img.shields.io/badge/Qt-6.8-41CD52?logo=qt&logoColor=white" alt="Qt 6.8">
  <img src="https://img.shields.io/badge/CMake%20%2B%20Ninja-064F8C?logo=cmake&logoColor=white" alt="CMake + Ninja">
  <img src="https://img.shields.io/badge/FFmpeg-embutido-007808?logo=ffmpeg&logoColor=white" alt="FFmpeg">
  <img src="https://img.shields.io/badge/Windows-x64-0078D6?logo=windows&logoColor=white" alt="Windows x64">
  <img src="https://img.shields.io/github/v/release/sharillas/Smart-Encoder?label=release" alt="Release">
</p>

<p align="center">
  Transcoder nativo para Windows (C++/Qt) para codecs de media server e de entrega,
  com extração do áudio para um <code>.wav</code> separado.<br>
  Alternativa livre e robusta, ao estilo do Adobe Media Encoder.
</p>

---

## O que faz

Converte vídeos de qualquer formato em lote para o codec escolhido.

**Regra de ouro do áudio:** **HAP**, **DXV**, **NotchLC** e **Sequência TIFF** geram sempre
**dois ficheiros** — vídeo (ou pasta de frames) sem áudio + `.wav` separado. Nos restantes
codecs (H.264, H.265, AV1, ProRes) o áudio vai **embebido** por defeito, com a opção de o
separar num `.wav` (quando não há áudio na fonte e se pede `.wav`, é gerado silêncio com a
mesma duração).

Interface escura/prateada com o design da linha **Smart**, botões grandes (touch),
**drag-and-drop** de ficheiros e pastas, fila com progresso por job, **estimativa de
tamanho**, consola de logs e **FFmpeg embutido** (nada para instalar à parte).

## Codecs de saída

| Codec | Alpha | Notas |
|-------|:-----:|-------|
| **HAP** | — | Codec GPU para media servers (Resolume, Pixera, disguise…) |
| **HAP Alpha** | ✔ | HAP com canal alpha |
| **HAP Q** | — | HAP Q (maior qualidade) |
| **DXV (Resolume)** | — | Resolume DXV3 (DXT1, sem alpha) — media server |
| **ProRes 422 HQ** | — | Intermédio de alta qualidade |
| **ProRes 4444** | ✔ | ProRes com canal alpha |
| **AV1** | — | SVT-AV1 (CRF por qualidade) |
| **H.264** | — | Entrega |
| **H.265 (HEVC)** | — | Entrega |
| **NotchLC** | ✔ | **Nativo (VfW), sem Adobe** — codec oficial da Notch instalado no sistema. Sem ele, fallback ProRes 422 HQ |
| **AV2** | — | Sem encoder no FFmpeg (experimental) — usa fallback AV1 |
| **Sequência TIFF** | ✔ | Exporta cada frame como `.tiff` numerado (pasta) + `.wav` |

Qualidade em três níveis simples: **Normal / Medium / High** (HAP, DXV, NotchLC e a
Sequência TIFF usam a sua qualidade/formato nativo, pelo que o seletor não se aplica a
estes). **FPS de saída** opcional (Original / 24 / 25 / 30 / 50 / 60) para todos os codecs
— converte o frame rate duplicando/descartando frames (mantém a duração). Áudio `.wav`
configurável (Sample Rate 48/44.1/96 kHz, Bit Depth 16/24/32-bit).

> **NotchLC nativo (sem Adobe):** o Smart Encoder codifica NotchLC diretamente pelo codec
> oficial da Notch (plugin QuickTime/AVI, `NotchLCCodec.dll`) através da API *Video for
> Windows* — alimenta os frames ao codec (`ICCompress`), escreve um AVI NotchLC e faz
> *remux* `-c copy` para `.mov`. Resultado: `.mov` NotchLC nativo (tag `nclc`, 12-bit com
> alpha), pronto para **Pixera**, disguise, Notch, etc. O instalador inclui o plugin da
> Notch como componente opcional; se o codec não estiver presente, a app faz fallback para
> ProRes 422 HQ. O **HAP** continua a ser a alternativa livre com alpha, também incluída.

> **DXV (Resolume):** `.mov` com codec DXV3 (DXT1). O Resolume exige dimensões múltiplas de
> 16, por isso o Smart Encoder faz *padding* automático para o múltiplo de 16 mais próximo
> (ex.: 1080 → 1088, com barra preta), tal como o Resolume Alley.

## Instalação

Descarrega e corre **`SmartEncoder-Setup-2.6.0.exe`** (nas Releases). Instala a app com o
**FFmpeg** e o **yt-dlp** já embutidos, cria atalhos no Menu Iniciar e, opcionalmente, no
Ambiente de Trabalho. O instalador inclui, como componente opcional, o **codec NotchLC**
(plugin QuickTime/AVI da Notch) necessário para a exportação NotchLC nativa.

## Utilização

1. Arrasta vídeos ou pastas para a lista (ou usa *Adicionar Vídeos* / *Pasta*).
2. Usa os **presets rápidos** (NotchLC / HAP / DXV / ProRes / H.264) ou define à mão o
   **codec**, **qualidade**, **FPS** e **modo de áudio** nas secções recolhíveis do painel
   (estilo Adobe Media Encoder).
3. Confere a **estimativa de tamanho** e carrega em **Converter**.

Ao selecionar um ficheiro na lista, a secção **INFO DO FICHEIRO** mostra os **metadados
completos** (via ffprobe: container, codec, resolução, pixel format, cor, FPS, bitrate,
áudio e todas as tags) ali mesmo no painel. O rodapé mostra **CPU / RAM / GPU** em tempo
real durante a conversão e o download.

Saídas: HAP/NotchLC geram `<nome>_<codec>.mov` (vídeo sem áudio) + `<nome>.wav`. Nos outros
codecs, por defeito gera-se um único `<nome>_<codec>.<ext>` com áudio embebido (ou vídeo +
`.wav` se escolheres o modo separado).

## Download (YouTube, Vimeo, Instagram…)

O separador **Download** usa o `yt-dlp` (embutido) com o FFmpeg incluído para descarregar de
YouTube, Vimeo, Instagram e 1000+ sites. Cola um ou mais URLs (um por linha), escolhe o
formato — **vídeo + áudio (.mp4)**, **só áudio (.wav)** ou **só vídeo** — a **resolução**
(Máxima / 2160p / 1440p / 1080p / 720p / 480p) e a pasta. O botão **Limpar** esvazia os
URLs para colar outro link. Os ficheiros descarregados são **adicionados automaticamente à
fila de conversão**.

> Usa apenas para conteúdo a que tens direito, respeitando os termos de cada plataforma.
> Conteúdo privado (ex.: Instagram) pode exigir início de sessão.

## Roadmap (próximas versões)

- **DXV com alpha** — o encoder desta build de FFmpeg só faz DXT1 (sem alpha); o alpha fica
  para uma build com DXT5/YCoCg
- **Importar sequências de imagens** (TIFF/PNG → vídeo)
- **PNG/JPEG → SVG** (vetorização sem perda de qualidade)

---

## Compilar a partir do código

Requisitos (Windows x64): **Qt 6.8**, **MSVC (VS2022 Build Tools)**, **CMake + Ninja**,
**Inno Setup 6** (para o instalador). O projeto usa um `FFmpeg` (build LGPL) embutido no deploy.

```bat
:: Build
scripts\build.cmd

:: Deploy autónomo (exe + DLLs do Qt + FFmpeg) -> dist\SmartEncoder
scripts\deploy.cmd

:: Instalador (Inno Setup) -> installer_output\SmartEncoder-Setup-2.6.0.exe
ISCC.exe installer.iss
```

> O deploy embute o FFmpeg e o `yt-dlp` (em `third_party/yt-dlp/yt-dlp.exe`).

### Estrutura

```
Smart Encoder/
├── CMakeLists.txt / CMakePresets.json
├── src/
│   ├── main.cpp, MainWindow.*          # app e janela principal
│   ├── WinDark.*                       # integração Windows
│   ├── core/                           # motor
│   │   ├── Settings, Tools, Probe
│   │   ├── Codecs                      # definições de codec + estimativa
│   │   ├── Job, JobRunner, Queue       # fila e execução (QProcess/ffmpeg)
│   │   ├── Downloader                  # yt-dlp (YouTube/Vimeo/…) -> fila
│   │   ├── SysMonitor                  # CPU/RAM/GPU (footer, PDH)
│   └── ui/ProgressDelegate.*           # barra de progresso na fila
├── tools/notchlc/se_notchlc.cpp        # helper nativo NotchLC (VfW/ICCompress)
├── resources/  theme.qss, resources.qrc, app.rc
├── assets/     logo, ícone, favicons
├── scripts/    build.cmd, deploy.cmd
└── installer.iss
```

## Capturas de ecrã

| Conversão (multi-codec) | Definições |
|-------------------------|------------|
| ![Conversão](assets/screenshots/convert.png) | ![Definições](assets/screenshots/settings.png) |
