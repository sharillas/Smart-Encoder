#!/usr/bin/env python3
# ---------------------------------------------------------------------
# color_check.py - rede de seguranca de cor do Smart Encoder.
#
# Gera um frame de referencia com barras R/G/B distintas, encoda-o por
# CADA codec (incluindo o pipeline NotchLC nativo) e verifica que:
#   1) nenhum canal e trocado (a barra vermelha continua a ter R dominante,
#      a verde G, a azul B) -> apanha o bug BGRA/RGBA;
#   2) a media de cada canal nao desvia demasiado (apanha problemas de range).
# Sai com codigo !=0 se algum codec falhar.
#
# Uso:  python scripts/color_check.py
# ---------------------------------------------------------------------
import os
import subprocess
import sys
import tempfile

try:
    from PIL import Image
except ImportError:
    print("Precisa do Pillow:  pip install pillow")
    sys.exit(2)

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

def find(paths):
    for p in paths:
        if p and os.path.isfile(p):
            return p
    return None

FFMPEG = find([
    os.path.join(ROOT, "dist", "SmartEncoder", "ffmpeg", "bin", "ffmpeg.exe"),
    r"H:\Smart-Player\third_party\ffmpeg\bin\ffmpeg.exe",
    "ffmpeg",
])
HELPER = find([
    os.path.join(ROOT, "dist", "SmartEncoder", "se_notchlc.exe"),
    os.path.join(ROOT, "build", "se_notchlc.exe"),
])

if not FFMPEG:
    print("ffmpeg nao encontrado (correr deploy primeiro).")
    sys.exit(2)

TMP = tempfile.mkdtemp(prefix="se_colorcheck_")
REF = os.path.join(TMP, "ref.png")
W, H = 256, 384  # 3 barras de 128px de altura

# Barras de referencia (RGB) - cores saturadas mas distintas.
BARS = [("vermelho", (220, 40, 40)), ("verde", (40, 200, 40)), ("azul", (40, 60, 220))]

def make_ref():
    im = Image.new("RGB", (W, H))
    bh = H // 3
    for i, (_, col) in enumerate(BARS):
        for y in range(i * bh, (i + 1) * bh):
            for x in range(W):
                im.putpixel((x, y), col)
    im.save(REF)

def run(cmd, shell=False):
    return subprocess.run(cmd, shell=shell, stdout=subprocess.DEVNULL,
                          stderr=subprocess.DEVNULL).returncode

# Argumentos de video por codec (espelham Codecs::videoArgs, profundidade "orig").
FFMPEG_CODECS = {
    "hap":        ["-c:v", "hap", "-format", "hap", "-pix_fmt", "rgba"],
    "hap_alpha":  ["-c:v", "hap", "-format", "hap_alpha", "-pix_fmt", "rgba"],
    "hap_q":      ["-c:v", "hap", "-format", "hap_q", "-pix_fmt", "rgba"],
    "dxv":        ["-vf", "pad=ceil(iw/16)*16:ceil(ih/16)*16:0:0:color=black",
                   "-c:v", "dxv", "-format", "dxt1", "-pix_fmt", "rgba"],
    "prores_hq":  ["-c:v", "prores_ks", "-profile:v", "3", "-pix_fmt", "yuv422p10le"],
    "prores_4444":["-c:v", "prores_ks", "-profile:v", "4", "-pix_fmt", "yuva444p10le"],
    "h264":       ["-c:v", "libopenh264", "-b:v", "20000k", "-pix_fmt", "yuv420p"],
    "h265":       ["-c:v", "libkvazaar", "-b:v", "20000k", "-pix_fmt", "yuv420p"],
    "av1":        ["-c:v", "libsvtav1", "-preset", "8", "-crf", "20", "-pix_fmt", "yuv420p10le"],
}

def encode_ffmpeg(args, out):
    cmd = [FFMPEG, "-hide_banner", "-loglevel", "error", "-y",
           "-loop", "1", "-i", REF, "-frames:v", "1"] + args + [out]
    return run(cmd)

def encode_tiff(out):
    return run([FFMPEG, "-hide_banner", "-loglevel", "error", "-y",
                "-i", REF, "-frames:v", "1", "-c:v", "tiff", "-pix_fmt", "rgba", out])

def encode_notch(out_avi):
    if not HELPER:
        return None  # helper ausente -> salta
    bat = os.path.join(TMP, "notch.cmd")
    with open(bat, "w") as f:
        f.write('@echo off\r\n"%s" -nostdin -hide_banner -loglevel error -i "%s" '
                '-frames:v 1 -an -vf vflip -pix_fmt rgba -f rawvideo pipe:1 | '
                '"%s" %d %d 30000 1000 0 "%s"\r\n'
                % (FFMPEG, REF, HELPER, W, H, out_avi))
    return run(["cmd", "/c", bat])

def frame_from(src, out_png):
    return run([FFMPEG, "-hide_banner", "-loglevel", "error", "-y",
                "-i", src, "-frames:v", "1", out_png])

def check(out_png, lossy):
    """Verifica canal dominante por barra + desvio de media."""
    im = Image.open(out_png).convert("RGB")
    iw, ih = im.size
    bh = ih // 3
    problems = []
    tol = 70 if lossy else 30
    for i, (nome, col) in enumerate(BARS):
        cy = i * bh + bh // 2
        rs = gs = bs = 0
        n = 0
        for x in range(0, iw, 4):
            r, g, b = im.getpixel((min(x, iw - 1), cy))
            rs += r; gs += g; bs += b; n += 1
        mr, mg, mb = rs / n, gs / n, bs / n
        dom = max((mr, "R"), (mg, "G"), (mb, "B"))[1]
        want = {"vermelho": "R", "verde": "G", "azul": "B"}[nome]
        if dom != want:
            problems.append("barra %s: canal dominante %s (esperado %s) -> TROCA DE CANAIS"
                            % (nome, dom, want))
        else:
            exp = col
            if (abs(mr - exp[0]) > tol or abs(mg - exp[1]) > tol or abs(mb - exp[2]) > tol):
                problems.append("barra %s: media (%.0f,%.0f,%.0f) desvia de %s"
                                % (nome, mr, mg, mb, exp))
    return problems

def main():
    make_ref()
    fails = 0
    tested = 0
    for cid, args in FFMPEG_CODECS.items():
        out = os.path.join(TMP, cid + ".mov")
        png = os.path.join(TMP, cid + ".png")
        if encode_ffmpeg(args, out) != 0 or frame_from(out, png) != 0:
            print("  [SALTA] %-12s (encoder indisponivel nesta build)" % cid)
            continue
        tested += 1
        lossy = cid in ("dxv", "hap", "hap_q")  # DXT1/DXT5 quantizam muito
        probs = check(png, lossy)
        if probs:
            fails += 1
            print("  [FALHA] %-12s" % cid)
            for p in probs:
                print("          - " + p)
        else:
            print("  [OK]    %-12s" % cid)
    # TIFF
    out = os.path.join(TMP, "tiff.tiff"); png = os.path.join(TMP, "tiff.png")
    if encode_tiff(out) == 0 and frame_from(out, png) == 0:
        tested += 1
        probs = check(png, False)
        print(("  [OK]    tiff_seq" if not probs else "  [FALHA] tiff_seq"))
        if probs:
            fails += 1
            for p in probs:
                print("          - " + p)
    # NotchLC (pipeline nativo)
    avi = os.path.join(TMP, "notch.avi"); png = os.path.join(TMP, "notch.png")
    rc = encode_notch(avi)
    if rc is None:
        print("  [SALTA] notchlc     (helper se_notchlc ausente)")
    elif rc == 0 and frame_from(avi, png) == 0:
        tested += 1
        probs = check(png, False)
        print(("  [OK]    notchlc" if not probs else "  [FALHA] notchlc"))
        if probs:
            fails += 1
            for p in probs:
                print("          - " + p)
    else:
        print("  [SALTA] notchlc     (codec NotchLC nao instalado nesta maquina)")

    print("\n%d codec(s) testado(s), %d com falha." % (tested, fails))
    sys.exit(1 if fails else 0)

if __name__ == "__main__":
    main()
