#include "Codecs.h"

namespace
{
double scaleFactor(int w, int h, double fps)
{
    double s = (double(w) * h) / (1920.0 * 1080.0);
    if (s <= 0.0)
        s = 1.0;
    const double f = fps > 0.0 ? fps / 30.0 : 1.0;
    return s * f;
}

int pick(Quality q, int n, int m, int h)
{
    return q == Quality::Normal ? n : (q == Quality::Medium ? m : h);
}

double pickd(Quality q, double n, double m, double h)
{
    return q == Quality::Normal ? n : (q == Quality::Medium ? m : h);
}
}

namespace Codecs
{

const QVector<CodecInfo> &all()
{
    static const QVector<CodecInfo> v = {
        {"hap",         "HAP",            ".mov", "hap",         false, true,  false, "Codec GPU para media servers"},
        {"hap_alpha",   "HAP Alpha",      ".mov", "hap_alpha",   true,  true,  false, "HAP com canal alpha"},
        {"hap_q",       "HAP Q",          ".mov", "hap_q",       false, true,  false, "HAP Q (maior qualidade)"},
        {"dxv",         "DXV (Resolume)", ".mov", "dxv",         false, true,  false, "Resolume DXV3 (DXT1) - media server, sem alpha"},
        {"dxv_alpha",   "DXV Alpha (via Resolume Alley)", ".mov", "dxv", true, false, false, "DXV com alpha: abre no Resolume Alley (FFmpeg nao encoda DXV alpha)"},
        {"prores_hq",   "ProRes 422 HQ",  ".mov", "prores_hq",   false, true,  true,  ""},
        {"prores_4444", "ProRes 4444",    ".mov", "prores_4444", true,  true,  true,  "Com canal alpha"},
        {"h264",        "H.264",          ".mp4", "h264",        false, true,  true,  ""},
        {"h265",        "H.265 (HEVC)",   ".mp4", "h265",        false, true,  true,  ""},
        {"av1",         "AV1",            ".mp4", "av1",         false, true,  true,  ""},
        {"av2",         "AV2",            ".mp4", "av2",         false, false, true,  "Sem encoder no FFmpeg (experimental)"},
        {"notchlc",     "NotchLC",        ".mov", "notch",       false, false, false, "Nativo (VfW) - mantem o alpha da fonte; qualidade nativa constante"},
        {"tiff_seq",    "Sequencia TIFF", "",     "tiff",        true,  true,  false, "Exporta cada frame como .tiff numerado (pasta)"},
        {"svg",         "SVG (vetorizar)", ".svg", "svg",        true,  false, true,  "PNG/JPEG -> SVG a cores (vtracer). So para imagens."},
    };
    return v;
}

const CodecInfo *find(const QString &id)
{
    for (const CodecInfo &c : all())
        if (c.id == id)
            return &c;
    return nullptr;
}

bool forcesSeparateAudio(const QString &id)
{
    // Media servers (HAP/DXV/NotchLC) e sequencias de imagens -> sempre video + .wav.
    return id.startsWith(QLatin1String("hap")) || id == QLatin1String("notchlc")
           || id == QLatin1String("dxv") || id == QLatin1String("tiff_seq");
}

bool supportsTenBit(const QString &id)
{
    return id == QLatin1String("h265") || id == QLatin1String("av1")
           || id == QLatin1String("prores_hq") || id == QLatin1String("prores_4444")
           || id == QLatin1String("tiff_seq");
}

QString pixFmtFor(const QString &id, const QString &bits)
{
    const bool ten = (bits == QLatin1String("10"));
    const bool eight = (bits == QLatin1String("8"));
    if (id == "hap" || id == "hap_alpha" || id == "hap_q" || id == "dxv")
        return QStringLiteral("rgba");
    if (id == "tiff_seq")
        return ten ? QStringLiteral("rgba64le") : QStringLiteral("rgba");
    if (id == "prores_hq")
        return QStringLiteral("yuv422p10le");      // ProRes HQ e sempre 10-bit
    if (id == "prores_4444")
        return QStringLiteral("yuva444p10le");
    if (id == "h264")
        return QStringLiteral("yuv420p");          // libopenh264: 8-bit
    if (id == "h265")
        return ten ? QStringLiteral("yuv420p10le") : QStringLiteral("yuv420p");
    if (id == "av1")
        return eight ? QStringLiteral("yuv420p") : QStringLiteral("yuv420p10le");
    return QString();
}

double bitrateMbps(const QString &id, Quality q, int w, int h, double fps)
{
    if (w <= 0 || h <= 0)
        { w = 1920; h = 1080; }
    if (fps <= 0.0)
        fps = 30.0;
    const double sc = scaleFactor(w, h, fps);
    const double raw = double(w) * h * fps;

    if (id == "hap")
        return raw * 0.5 * 8.0 / 1e6;          // DXT1 ~4 bpp
    if (id == "hap_alpha" || id == "hap_q")
        return raw * 1.0 * 8.0 / 1e6;          // DXT5 ~8 bpp
    if (id == "prores_hq")
        return 220.0 * sc * pickd(q, 0.55, 0.78, 1.0);
    if (id == "prores_4444")
        return 330.0 * sc * pickd(q, 0.55, 0.78, 1.0);
    if (id == "h264")
        return pickd(q, 8.0, 14.0, 24.0) * sc;
    if (id == "h265")
        return pickd(q, 5.0, 9.0, 16.0) * sc;
    if (id == "av1")
        return pickd(q, 4.0, 7.0, 12.0) * sc;
    if (id == "notchlc")
        return raw * 0.17 * 8.0 / 1e6;         // NotchLC ~0.17 bytes/px/frame (qualidade constante)
    if (id == "dxv")
        return raw * 0.5 * 8.0 / 1e6;          // DXV DXT1 ~4 bpp
    if (id == "tiff_seq")
        return raw * 4.0 * 8.0 / 1e6;          // TIFF rgba ~ sem compressao (estimativa alta)
    return 0.0;
}

QStringList videoArgs(const QString &id, Quality q, int w, int h, double fps)
{
    if (id == "hap")
        return {"-c:v", "hap", "-format", "hap", "-pix_fmt", "rgba"};
    if (id == "hap_alpha")
        return {"-c:v", "hap", "-format", "hap_alpha", "-pix_fmt", "rgba"};
    if (id == "hap_q")
        return {"-c:v", "hap", "-format", "hap_q", "-pix_fmt", "rgba"};

    if (id == "dxv")
        // Resolume exige dimensoes multiplas de 16 -> padding com preto (como o Alley).
        return {"-vf", "pad=ceil(iw/16)*16:ceil(ih/16)*16:0:0:color=black",
                "-c:v", "dxv", "-format", "dxt1", "-pix_fmt", "rgba"};
    if (id == "tiff_seq")   // o output e um padrao %05d.tiff (tratado no JobRunner)
        return {"-c:v", "tiff", "-pix_fmt", "rgba"};

    if (id == "prores_hq")
        return {"-c:v", "prores_ks", "-profile:v", "3", "-vendor", "apl0",
                "-pix_fmt", "yuv422p10le",
                "-qscale:v", QString::number(pick(q, 11, 7, 4))};
    if (id == "prores_4444")
        return {"-c:v", "prores_ks", "-profile:v", "4", "-vendor", "apl0",
                "-pix_fmt", "yuva444p10le",
                "-qscale:v", QString::number(pick(q, 9, 6, 4))};

    if (id == "h264") {
        const int kbps = int(bitrateMbps(id, q, w, h, fps) * 1000.0);
        return {"-c:v", "libopenh264", "-b:v", QString("%1k").arg(kbps),
                "-pix_fmt", "yuv420p"};
    }
    if (id == "h265") {
        const int kbps = int(bitrateMbps(id, q, w, h, fps) * 1000.0);
        return {"-c:v", "libkvazaar", "-b:v", QString("%1k").arg(kbps),
                "-pix_fmt", "yuv420p"};
    }
    if (id == "av1")
        return {"-c:v", "libsvtav1", "-preset", "6",
                "-crf", QString::number(pick(q, 36, 30, 24)),
                "-pix_fmt", "yuv420p10le"};

    return {};   // av2 / notchlc: tratados fora do ffmpeg
}

QString qualityId(Quality q)
{
    return q == Quality::Normal ? "normal" : (q == Quality::Medium ? "medium" : "high");
}

Quality qualityFromId(const QString &s)
{
    if (s == "high")
        return Quality::High;
    if (s == "medium")
        return Quality::Medium;
    return Quality::Normal;
}

QString qualityName(Quality q)
{
    return q == Quality::Normal ? "Normal" : (q == Quality::Medium ? "Medium" : "High");
}

}
