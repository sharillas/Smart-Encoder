#!/usr/bin/env bash
# FFmpeg LGPL (sem --enable-gpl / --enable-nonfree), DLLs partilhadas.
set -e
ROOT=/h/Tools/mpvbuild
PREFIX=$ROOT/prefix
cd $ROOT
if [ ! -d ffmpeg ]; then
  git clone --depth 1 -b n9.0.3 https://github.com/FFmpeg/FFmpeg.git ffmpeg > /tmp/ffclone.log 2>&1
fi
cd ffmpeg
git log -1 --format='ffmpeg %h %d'
./configure --prefix=$PREFIX \
  --target-os=mingw32 --arch=x86_64 \
  --enable-shared --disable-static \
  --disable-programs --disable-doc --disable-debug \
  --enable-libdav1d --enable-d3d11va --enable-dxva2 \
  > /tmp/ffconf.log 2>&1 || { tail -30 /tmp/ffconf.log; tail -40 ffbuild/config.log; exit 1; }
# Licenca efetiva segundo o proprio configure
grep -E '^License:' /tmp/ffconf.log || true
grep -E 'enable-gpl|nonfree' /tmp/ffconf.log || echo "sem gpl/nonfree no configure"
make -j8 > /tmp/ffmake.log 2>&1 || { tail -30 /tmp/ffmake.log; exit 1; }
make install > /tmp/ffinst.log 2>&1
ls $PREFIX/bin/*.dll
PKG_CONFIG_PATH=$PREFIX/lib/pkgconfig pkg-config --modversion libavcodec libavformat
