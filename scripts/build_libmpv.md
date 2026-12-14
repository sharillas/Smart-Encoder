# libmpv LGPL para o separador PLAYER

O separador **PLAYER** usa o `libmpv-2.dll` compilado a partir do fork
[sharillas/mpv](https://github.com/sharillas/mpv) em modo **LGPL** (`-Dgpl=false`),
com um **FFmpeg LGPL** (sem `--enable-gpl` / `--enable-nonfree`) em DLLs partilhadas.
Assim o Smart Encoder pode continuar a ser distribuído com licença própria: as
bibliotecas LGPL são ligadas dinamicamente e podem ser substituídas pelo utilizador.

## Passos (MSYS2 UCRT64)

1. MSYS2 em `H:\Tools\msys64` (base oficial `msys2-base-x86_64-*.tar.xz`), depois
   `pacman-key --init && pacman-key --populate msys2 && pacman -Syuu`.
2. `libmpv/01_deps.sh` — toolchain (GCC, Meson, NASM) e dependências permissivas/LGPL
   (libass, libplacebo, freetype, harfbuzz, fribidi, dav1d, shaderc, spirv-cross, lcms2).
3. `libmpv/02_ffmpeg.sh` — FFmpeg (tag estável) LGPL 2.1+, partilhado, com dav1d e
   D3D11VA/DXVA2. O `configure` tem de mostrar `License: LGPL version 2.1 or later`.
4. `libmpv/03_mpv.sh` — mpv do fork com `-Dgpl=false -Dlibmpv=true -Dcplayer=false`.
5. `libmpv/04_collect.sh` — copia `libmpv-2.dll` + dependências (via `ldd`) + licenças
   para `third_party/mpv/dist/`, que o `deploy.cmd` copia para `dist\SmartEncoder\mpv\`.

Os scripts usam `/h/Tools/mpvbuild` como pasta de trabalho. Os binários não entram no
repositório (ver `.gitignore`).
