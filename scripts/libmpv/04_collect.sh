#!/usr/bin/env bash
# Junta libmpv-2.dll + as DLLs de que depende (so as que nao sao do Windows) e as
# licencas numa pasta pronta a distribuir: /h/Smart Encoder/third_party/mpv/dist
set -e
ROOT=/h/Tools/mpvbuild
PREFIX=$ROOT/prefix
OUT=$ROOT/dist
rm -rf "$OUT"
mkdir -p "$OUT/licenses"
export PATH=$PREFIX/bin:$PATH
cp $PREFIX/bin/libmpv-2.dll "$OUT/"
# dependencias recursivas fora de /c/Windows
for i in 1 2 3 4 5; do
  for f in "$OUT"/*.dll; do
    ldd "$f" | awk '{print $3}' | grep -viE '^/c/windows|^$|not' | while read -r d; do
      b=$(basename "$d")
      [ -f "$OUT/$b" ] || cp "$d" "$OUT/"
    done
  done
done
ls "$OUT"/*.dll | xargs -n1 basename | sort > "$OUT/dlls.txt"
# Licencas: mpv (LGPL), FFmpeg (LGPL) e as das dependencias instaladas pelo pacman.
cp $ROOT/mpv/LICENSE.LGPL "$OUT/licenses/mpv-LGPL.txt"
cp $ROOT/mpv/Copyright "$OUT/licenses/mpv-Copyright.txt"
cp $ROOT/ffmpeg/COPYING.LGPLv2.1 "$OUT/licenses/FFmpeg-LGPLv2.1.txt"
for d in $(cat "$OUT/dlls.txt"); do
  pkg=$(pacman -Qoq /ucrt64/bin/$d 2>/dev/null || true)
  [ -n "$pkg" ] || continue
  for lic in /ucrt64/share/licenses/${pkg#mingw-w64-ucrt-x86_64-}/*; do
    [ -f "$lic" ] && cp "$lic" "$OUT/licenses/${pkg#mingw-w64-ucrt-x86_64-}-$(basename "$lic")"
  done
  echo "$d <- $pkg $(pacman -Qi $pkg | awk -F': ' '/^Licen/{print $2}')" >> "$OUT/licenses/PACKAGES.txt"
done
echo "--- DLLs:"; cat "$OUT/dlls.txt"
echo "--- pacotes/licencas:"; cat "$OUT/licenses/PACKAGES.txt" 2>/dev/null || true
du -sh "$OUT"
FINAL="/h/Smart Encoder/third_party/mpv/dist"
rm -rf "$FINAL"; mkdir -p "$FINAL"; cp -r "$OUT"/. "$FINAL"/
echo copiado para $FINAL
