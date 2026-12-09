#pragma once

#include <QString>
#include <QStringList>

// Localizacao de ferramentas externas (ffmpeg / ffprobe) e extensoes de video.
namespace Tools
{
// Resolve 'ffmpeg' ou 'ffprobe': override manual -> pastas junto ao exe -> PATH.
QString resolve(const QString &stem, const QString &override = QString());

// Pasta do executavel.
QString appDir();

// Caminho para o helper se_notchlc.exe (junto ao exe), ou vazio se ausente.
QString notchHelper();

// True se o encoder NotchLC nativo esta disponivel (helper presente + codec
// VfW NotchLC instalado). Resultado em cache no primeiro uso.
bool notchNativeAvailable();

// Caminho para o yt-dlp.exe (junto ao exe), ou vazio se ausente.
QString ytdlp();

// Caminho para o vtracer.exe (vetorizacao PNG/JPEG -> SVG), ou vazio se ausente.
QString vtracer();

// Caminho para o Resolume Alley.exe (hand-off DXV com alpha). 'override' tem
// prioridade; senao procura nas pastas tipicas. Vazio se nao encontrado.
QString alley(const QString &override = QString());

// Pasta do ffmpeg embutido (para --ffmpeg-location do yt-dlp), ou vazio.
QString ffmpegDir();

// Extensoes de video suportadas (com ponto, minusculas).
const QStringList &videoExtensions();

// True se o caminho tem extensao de video suportada.
bool isVideoFile(const QString &path);
}
