#pragma once

#include <QString>

// Sondagem de media (duracao / existencia de audio) via ffprobe/ffmpeg.
namespace Probe
{
// Duracao em segundos; -1 se desconhecida.
double duration(const QString &ffprobe, const QString &ffmpeg,
                const QString &src);

// True se existir pelo menos uma faixa de audio.
bool hasAudio(const QString &ffprobe, const QString &ffmpeg,
              const QString &src);
}
