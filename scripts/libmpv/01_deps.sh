#!/usr/bin/env bash
# Toolchain + dependencias (licencas permissivas/LGPL) para libmpv LGPL.
set -e
P=mingw-w64-ucrt-x86_64
pacman -S --needed --noconfirm --noprogressbar \
  git make diffutils \
  $P-gcc $P-binutils $P-pkgconf $P-meson $P-ninja $P-nasm $P-python \
  $P-libass $P-libplacebo $P-lcms2 $P-zlib $P-dav1d $P-shaderc $P-spirv-cross \
  $P-vulkan-headers $P-vulkan-loader $P-libjpeg-turbo $P-freetype $P-harfbuzz $P-fribidi \
  > /tmp/inst.log 2>&1 || { tail -20 /tmp/inst.log; exit 1; }
tail -3 /tmp/inst.log
gcc --version | head -1
meson --version
nasm -v
pkg-config --modversion libass libplacebo dav1d
