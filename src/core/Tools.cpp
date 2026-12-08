#include "Tools.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>

namespace Tools
{

QString appDir()
{
    return QCoreApplication::applicationDirPath();
}

QString resolve(const QString &stem, const QString &override)
{
    if (!override.isEmpty() && QFileInfo::exists(override))
        return override;

    const QString exe = stem + ".exe";
    const QString base = appDir();
    const QStringList candidates = {
        base + "/ffmpeg/bin/" + exe,
        base + "/ffmpeg/" + exe,
        base + "/deps/" + exe,
        base + "/" + exe,
    };
    for (const QString &c : candidates) {
        if (QFileInfo::exists(c))
            return QDir::toNativeSeparators(c);
    }

    const QString inPath = QStandardPaths::findExecutable(stem);
    if (!inPath.isEmpty())
        return inPath;

    return QString();
}

const QStringList &videoExtensions()
{
    static const QStringList exts = {
        ".mov", ".mp4", ".m4v", ".mkv", ".avi", ".wmv", ".flv", ".webm",
        ".mpg", ".mpeg", ".mts", ".m2ts", ".ts", ".mxf", ".dv", ".3gp",
        ".ogv", ".vob", ".r3d", ".braw",
    };
    return exts;
}

bool isVideoFile(const QString &path)
{
    const QString suffix = "." + QFileInfo(path).suffix().toLower();
    return videoExtensions().contains(suffix);
}

}
