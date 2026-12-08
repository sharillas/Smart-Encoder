#pragma once

#include <QString>

struct MediaInfo {
    double duration = -1.0;   // segundos
    bool hasAudio = false;
    int width = 0;
    int height = 0;
    double fps = 0.0;
};

// Sondagem de media via ffprobe/ffmpeg.
namespace Probe
{
// Tudo de uma vez (duracao, audio, dimensoes, fps).
MediaInfo info(const QString &ffprobe, const QString &ffmpeg, const QString &src);

// Atalhos (compatibilidade).
double duration(const QString &ffprobe, const QString &ffmpeg, const QString &src);
bool hasAudio(const QString &ffprobe, const QString &ffmpeg, const QString &src);
}
