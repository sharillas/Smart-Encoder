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

Converte vídeos de qualquer formato em lote para o codec escolhido, **sempre sem áudio
no vídeo**, e extrai **sempre** a faixa de áudio para um `.wav` separado (ou gera silêncio
com a mesma duração quando não há áudio).

Interface escura/prateada com o design da linha **Smart**, botões grandes (touch),
**drag-and-drop** de ficheiros e pastas, fila com progresso por job, **estimativa de
tamanho**, consola de logs e **FFmpeg embutido** (nada para instalar à parte).

## Codecs de saída

| Codec | Alpha | Notas |
|-------|:-----:|-------|
| **HAP** | — | Codec GPU para media servers (Resolume, Pixera, disguise…) |
| **HAP Alpha** | ✔ | HAP com canal alpha |
| **HAP Q** | — | HAP Q (maior qualidade) |
| **ProRes 422 HQ** | — | Intermédio de alta qualidade |
| **ProRes 4444** | ✔ | ProRes com canal alpha |
| **AV1** | — | SVT-AV1 (CRF por qualidade) |
| **H.264** | — | Entrega |
| **H.265 (HEVC)** | — | Entrega |
| **NotchLC** | ✔ | Encoder proprietário da Notch — só com APT licenciado; senão usa fallback. **Alternativa livre: HAP** |
| **AV2** | — | Sem encoder no FFmpeg (experimental) — usa fallback |

Qualidade em três níveis simples: **Normal / Medium / High**. Áudio `.wav` configurável
(Sample Rate 48/44.1/96 kHz, Bit Depth 16/24/32-bit).

> **Sobre o NotchLC:** não existe forma livre e standalone de *encodar* NotchLC — o encoder
> é proprietário da Notch (plugin do Adobe, ou ferramentas APT/SDK licenciadas). Para media
> servers, o **HAP** é a alternativa livre equivalente em `.mov` com alpha, e está incluído.

## Instalação

Descarrega e corre **`SmartEncoder-Setup-2.0.0.exe`** (nas Releases). Instala a app com o
FFmpeg já embutido, cria atalhos no Menu Iniciar e, opcionalmente, no Ambiente de Trabalho.

## Utilização

1. Arrasta vídeos ou pastas para a lista (ou usa *Adicionar Vídeos* / *Pasta*).
2. Escolhe o **codec de saída**, a **qualidade** e a pasta de saída.
3. Confere a **estimativa de tamanho** e carrega em **Converter**.

Para cada vídeo são gerados `<nome>_<codec>.<ext>` (vídeo sem áudio) e `<nome>.wav` (áudio).

---

## Compilar a partir do código

Requisitos (Windows x64): **Qt 6.8**, **MSVC (VS2022 Build Tools)**, **CMake + Ninja**,
**Inno Setup 6** (para o instalador). O projeto usa um `FFmpeg` (build LGPL) embutido no deploy.

```bat
:: Build
scripts\build.cmd

:: Deploy autónomo (exe + DLLs do Qt + FFmpeg) -> dist\SmartEncoder
scripts\deploy.cmd

:: Instalador (Inno Setup) -> installer_output\SmartEncoder-Setup-2.0.0.exe
ISCC.exe installer.iss
```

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
│   └── ui/ProgressDelegate.*           # barra de progresso na fila
├── resources/  theme.qss, resources.qrc, app.rc
├── assets/     logo, ícone, favicons
├── scripts/    build.cmd, deploy.cmd
└── installer.iss
```

## Capturas de ecrã

| Conversão (multi-codec) | Definições |
|-------------------------|------------|
| ![Conversão](assets/screenshots/convert.png) | ![Definições](assets/screenshots/settings.png) |
