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
| **DXV Alpha (via Alley)** | ✔ | DXV com alpha — hand-off para o Resolume Alley (o FFmpeg não encoda DXV alpha) |
| **ProRes 422 HQ** | — | Intermédio de alta qualidade |
| **ProRes 4444** | ✔ | ProRes com canal alpha |
| **AV1** | — | SVT-AV1 (CRF por qualidade) |
| **H.264** | — | Entrega |
| **H.265 (HEVC)** | — | Entrega |
| **NotchLC** | ✔ | **Nativo (VfW), sem Adobe** — codec oficial da Notch instalado no sistema. Sem ele, fallback ProRes 422 HQ |
| **AV2** | — | Sem encoder no FFmpeg (experimental) — usa fallback AV1 |
| **Sequência TIFF** | ✔ | Exporta cada frame como `.tiff` numerado (pasta) + `.wav` |
| **SVG (vetorizar)** | ✔ | **PNG/JPEG → SVG** a cores (vetorização com vtracer). Só para imagens |

Qualidade em três níveis simples: **Normal / Medium / High** (HAP, DXV, NotchLC e a
Sequência TIFF usam a sua qualidade/formato nativo, pelo que o seletor não se aplica a
estes). **FPS de saída** opcional (Original / 24 / 25 / 30 / 50 / 60) para todos os codecs
— converte o frame rate duplicando/descartando frames (mantém a duração). Áudio `.wav`
configurável (Sample Rate 48/44.1/96 kHz, Bit Depth 16/24/32-bit).

**Cor na saída** (secção **COR**): **profundidade** (Original / 8-bit / 10-bit — 10-bit em
H.265, AV1, ProRes e TIFF), **gama/range** (Original / Completa RGB full / Limitada TV), 
**espaço de cor** (Original / BT.709) e **Reduzir banding** — suaviza degradês cortados
(ex.: vídeos descarregados do LinkedIn). A gama e o espaço de cor são aplicados por
*tagging* do stream (robusto mesmo em fontes sem tags de cor). Os downloads herdam estas
opções via fila de conversão.

> **NotchLC nativo (sem Adobe):** o Smart Encoder codifica NotchLC diretamente pelo codec
> oficial da Notch (plugin QuickTime/AVI, `NotchLCCodec.dll`) através da API *Video for
> Windows* — alimenta os frames ao codec (`ICCompress`) e escreve **diretamente** o `.mov`
> final (sem AVI intermédio nem remux; `mdat`/`co64` de 64 bits, **sem limite de 4 GB**).
> Resultado: `.mov` NotchLC nativo (tag `nclc`, 12-bit), pronto para **Pixera**, disguise,
> Notch, etc. O instalador inclui o plugin da
> Notch como componente opcional; se o codec não estiver presente, a app faz fallback para
> ProRes 422 HQ. O **HAP** continua a ser a alternativa livre com alpha, também incluída.

> **DXV (Resolume):** `.mov` com codec DXV3 (DXT1). O Resolume exige dimensões múltiplas de
> 16, por isso o Smart Encoder faz *padding* automático para o múltiplo de 16 mais próximo
> (ex.: 1080 → 1088, com barra preta), tal como o Resolume Alley.

## Instalação

Duas opções nas **Releases**:

- **Instalador** — `SmartEncoder-Setup-2.11.0.exe`: instala em *Program Files*, cria atalhos
  no Menu Iniciar (e opcionalmente no Ambiente de Trabalho), traz desinstalador e, como
  componente opcional, o **codec NotchLC** (plugin QuickTime/AVI da Notch) para a exportação
  NotchLC nativa.
- **Portátil** — `SmartEncoder-v2.11.0-portable.exe`: um `.exe` auto-extraível; corre,
  extrai a pasta **SmartEncoder** e abres o **`SmartEncoder.exe`**. Não instala nada.

Ambas trazem o **FFmpeg**, o **yt-dlp** e o **vtracer** já embutidos. Para a exportação
**NotchLC nativa** o codec oficial da Notch tem de estar no sistema; sem ele, a app faz
fallback para ProRes 422 HQ.

**Atualização automática:** ao arrancar (com internet) a app verifica se há versão mais
recente no GitHub. Se houver, **descarrega o instalador em segundo plano**, confirma o
tamanho e o **SHA-256** publicados pelo GitHub e, quando não houver nenhuma conversão ou
download a decorrer, mostra *"a instalar vX em 10 s · agora · adiar"*: fecha-se, instala
(o Windows pede confirmação de administrador) e **abre de novo já atualizada**. Na versão
portátil a nova versão é descarregada para junto da pasta da app.

## Utilização

1. Arrasta vídeos ou pastas para a lista (ou usa *Adicionar Vídeos* / *Pasta*).
2. Usa os **presets rápidos** (NotchLC / HAP / DXV / ProRes / H.264) ou define à mão o
   **codec**, **qualidade**, **FPS**, **modo de áudio** e as opções de **COR**
   (profundidade, gama, espaço de cor, reduzir banding) nas secções recolhíveis do painel
   (estilo Adobe Media Encoder).
3. Confere a **estimativa de tamanho** e carrega em **Converter**.

Ao selecionar um ficheiro na lista, a secção **INFO DO FICHEIRO** mostra os **metadados
completos** (via ffprobe: container, codec, resolução, pixel format, cor, FPS, bitrate,
áudio e todas as tags) ali mesmo no painel. O rodapé mostra **CPU / RAM / GPU** em tempo
real durante a conversão e o download.

Saídas: HAP/NotchLC geram `<nome>_<codec>.mov` (vídeo sem áudio) + `<nome>.wav`. Nos outros
codecs, por defeito gera-se um único `<nome>_<codec>.<ext>` com áudio embebido (ou vídeo +
`.wav` se escolheres o modo separado).

## Editor (cortar antes de converter)

O separador **Editor** permite cortar cada vídeo da fila **antes** de o converter, sem
ferramentas externas:

- **IN / OUT** (teclas `I` / `O`) - início e fim do vídeo final;
- **Marca A / Marca B + Cortar A→B** (teclas `A`, `B`, `Delete`) - remove trechos do meio
  (quantos quiseres; `Ctrl+Z` desfaz o último);
- pré-visualização **exata ao frame**, timeline com miniaturas, navegação frame a frame
  (`←` / `→`, `Shift` = 1 s).

A edição fica guardada no item da fila (aparece `✂` com a duração final) e é aplicada na
conversão a **todos os codecs** (incluindo NotchLC nativo e sequências) e ao **`.wav`**,
que é cortado **exatamente na mesma amostra** - vídeo e áudio continuam sincronizados.
Duplo clique num item da fila abre-o no Editor.

## Player (testar HAP / NotchLC / DXV / ProRes)

O separador **Player** reproduz os ficheiros da fila e os já convertidos (ou qualquer
ficheiro que abras/arrastes) com o motor do **[mpv](https://github.com/sharillas/mpv)**
(libmpv, descodificação por GPU quando disponível): reproduzir/pausa, frame a frame,
loop, velocidade, volume e uma linha de informação com codec, resolução, fps, formato de
pixel, descodificação (GPU/CPU) e **frames perdidos** - útil para validar um ficheiro antes
de o levar para o media server. Requer `libmpv-2.dll` junto ao executável; sem ela o
resto do Smart Encoder funciona normalmente.

## Download (YouTube, Vimeo, Instagram…)

O separador **Download** usa o `yt-dlp` (embutido) com o FFmpeg incluído para descarregar de
YouTube, Vimeo, Instagram e 1000+ sites. Cola um ou mais URLs (um por linha), escolhe o
formato — **vídeo + áudio (.mp4)**, **só áudio (.wav)** ou **só vídeo** — a **resolução**
(Máxima / 2160p / 1440p / 1080p / 720p / 480p) e a pasta. O botão **Limpar** esvazia os
URLs para colar outro link. Os ficheiros descarregados são **adicionados automaticamente à
fila de conversão**.

O log mostra o título, a resolução e o progresso (vídeo e áudio, com velocidade e tempo
restante). Erros temporários do YouTube (links expirados, 403/429, quedas de ligação) são
repetidos automaticamente. Para o YouTube, o `yt-dlp` usa o **[Deno](https://deno.com)**
(embutido, licença MIT) para resolver os desafios JavaScript dos links — sem ele o YouTube
pode limitar a velocidade ou invalidar links a meio, sobretudo em 4K.

> Usa apenas para conteúdo a que tens direito, respeitando os termos de cada plataforma.
> Conteúdo privado (ex.: Instagram) pode exigir início de sessão.

## Importar sequências de imagens

Arrasta uma **pasta de frames** ou seleciona imagens numeradas (`frame_0001.tiff`,
`frame_0002.tiff`, …) — o Smart Encoder deteta a sequência automaticamente, agrupa-a num
único job e converte-a para qualquer codec (HAP, NotchLC, ProRes, H.264…). Formatos
suportados: **TIFF, PNG, JPEG, BMP, TGA, DPX, EXR**. O **FPS de entrada** (secção VÍDEO,
por defeito **60**) define a cadência com que os frames são lidos. Sequências não têm áudio,
pelo que não geram `.wav`.

## PNG/JPEG → SVG (vetorização)

Adiciona uma **imagem** (PNG, JPEG, BMP, TGA…), escolhe o codec **SVG (vetorizar)** e o
Smart Encoder converte-a para **SVG a cores** com o [vtracer](https://github.com/visioncortex/vtracer)
(embutido). O seletor de **qualidade** controla o detalhe: Normal (mais limpo/leve),
Medium (equilibrado) ou High (mais cor e detalhe). SVG só aceita imagens — para vídeo ou
sequências usa outro codec.

## DXV com alpha (via Resolume Alley)

O **FFmpeg não encoda DXV com alpha** — o seu encoder só faz DXV3 DXT1 (sem alpha), em
qualquer versão. Para DXV com transparência, o Smart Encoder faz **hand-off para o
[Resolume Alley](https://resolume.com/software/alley)** (ferramenta oficial gratuita, a
única que encoda DXV alpha de forma fiável): escolhe o codec **DXV Alpha (via Resolume
Alley)**, carrega em **Abrir no Alley**, e os ficheiros da fila abrem no Alley — lá escolhes
uma opção *With Alpha* e carregas em Convert. A app deteta o Alley nas pastas habituais; se
não o encontrar, pede para indicar o `Alley.exe` (fica guardado).

> Em alternativa, para transparência com encode nativo (sem Alley), usa **HAP Alpha** — é
> suportado e acelerado por GPU no Resolume.

## Roadmap (próximas versões)

- **Barra de título personalizada** (frameless)

---

## Compilar a partir do código

Requisitos (Windows x64): **Qt 6.8**, **MSVC (VS2022 Build Tools)**, **CMake + Ninja**,
**Inno Setup 7** (para o instalador) e **Python + Pillow** (para o teste de cor). O projeto
usa um `FFmpeg` (build LGPL) embutido no deploy.

```bat
:: Build
scripts\build.cmd

:: Deploy autónomo (exe + DLLs do Qt + FFmpeg) -> dist\SmartEncoder
scripts\deploy.cmd

:: Instalador (Inno Setup) -> installer_output\SmartEncoder-Setup-2.11.0.exe
ISCC.exe installer.iss

:: Rede de seguranca de cor (verifica que nenhum codec troca canais R/G/B)
python scripts\color_check.py
```

> O deploy embute o FFmpeg, o `yt-dlp` (`third_party/yt-dlp/yt-dlp.exe`) e o `vtracer`
> (`third_party/vtracer/vtracer.exe`, da release oficial de visioncortex/vtracer).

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
