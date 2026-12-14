#!/usr/bin/env bash
# libmpv LGPL a partir do fork github.com/sharillas/mpv (-Dgpl=false).
set -e
ROOT=/h/Tools/mpvbuild
PREFIX=$ROOT/prefix
export PKG_CONFIG_PATH=$PREFIX/lib/pkgconfig:$PKG_CONFIG_PATH
cd $ROOT
if [ ! -d mpv ]; then
  git clone --depth 1 https://github.com/sharillas/mpv.git mpv > /tmp/mpvclone.log 2>&1
fi
cd mpv
git log -1 --format='mpv (fork sharillas) %h %cd'
rm -rf build
meson setup build --prefix=$PREFIX --buildtype=release \
  -Dgpl=false -Dlibmpv=true -Dcplayer=false \
  -Dlua=disabled -Djavascript=disabled -Dlibarchive=disabled -Duchardet=disabled \
  -Drubberband=disabled -Dvapoursynth=disabled -Dzimg=disabled -Dlibbluray=disabled \
  -Ddvdnav=disabled -Dcdda=disabled -Dmanpage-build=disabled -Dhtml-build=disabled \
  -Dd3d11=enabled -Dshaderc=enabled -Dspirv-cross=enabled -Dlcms2=enabled \
  > /tmp/mpvconf.log 2>&1 || { tail -40 /tmp/mpvconf.log; exit 1; }
grep -iE 'gpl|License' /tmp/mpvconf.log | head -5 || true
meson compile -C build > /tmp/mpvmake.log 2>&1 || { tail -40 /tmp/mpvmake.log; exit 1; }
meson install -C build > /tmp/mpvinst.log 2>&1
ls -la $PREFIX/bin/libmpv-2.dll
