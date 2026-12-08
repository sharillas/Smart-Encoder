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

// Extensoes de video suportadas (com ponto, minusculas).
const QStringList &videoExtensions();

// True se o caminho tem extensao de video suportada.
bool isVideoFile(const QString &path);
}
