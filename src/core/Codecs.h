#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

enum class Quality { Normal, Medium, High };

struct CodecInfo {
    QString id;        // identificador interno
    QString name;      // nome a mostrar
    QString ext;       // extensao do container (.mov/.mp4)
    QString suffix;    // sufixo no nome de saida
    bool alpha;        // tem/usa canal alpha
    bool ffmpegNative; // codificado pelo ffmpeg incluido
    bool honorsQuality;// usa Normal/Medium/High
    QString note;      // nota (ex.: requisitos)
};

namespace Codecs
{
const QVector<CodecInfo> &all();
const CodecInfo *find(const QString &id);

// Regra de ouro: HAP e NotchLC exigem sempre .wav separado + video sem audio.
bool forcesSeparateAudio(const QString &id);

// pix_fmt desejado para o codec na profundidade pedida ("orig"|"8"|"10").
QString pixFmtFor(const QString &id, const QString &bits);

// True se o codec suporta saida a 10-bit.
bool supportsTenBit(const QString &id);

// Argumentos de video (sem audio) para um codec nativo do ffmpeg.
// Vazio para codecs nao nativos (NotchLC, AV2).
QStringList videoArgs(const QString &id, Quality q, int widthForBitrate = 1920,
                      int heightForBitrate = 1080, double fps = 30.0);

// Bitrate estimado (Mbps) para estimativa de tamanho.
double bitrateMbps(const QString &id, Quality q, int w, int h, double fps);

QString qualityId(Quality q);     // "normal"|"medium"|"high"
Quality qualityFromId(const QString &s);
QString qualityName(Quality q);   // "Normal"|"Medium"|"High"
}
