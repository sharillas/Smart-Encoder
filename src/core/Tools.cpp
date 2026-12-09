#include "Tools.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QProcess>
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

QString notchHelper()
{
    const QString base = appDir();
    const QStringList candidates = {
        base + "/se_notchlc.exe",
        base + "/deps/se_notchlc.exe",
    };
    for (const QString &c : candidates) {
        if (QFileInfo::exists(c))
            return QDir::toNativeSeparators(c);
    }
    return QString();
}

bool notchNativeAvailable()
{
    static int cached = -1;
    if (cached >= 0)
        return cached == 1;

    const QString h = notchHelper();
    if (h.isEmpty()) {
        cached = 0;
        return false;
    }
    QProcess p;
#ifdef Q_OS_WIN
    p.setCreateProcessArgumentsModifier(
        [](QProcess::CreateProcessArguments *a) { a->flags |= 0x08000000; });
#endif
    p.start(h, {"--check"});
    if (!p.waitForStarted(3000)) {
        cached = 0;
        return false;
    }
    p.waitForFinished(6000);
    cached = (p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0) ? 1 : 0;
    return cached == 1;
}

QString ytdlp()
{
    const QString base = appDir();
    const QStringList candidates = {
        base + "/yt-dlp/yt-dlp.exe",
        base + "/yt-dlp.exe",
        base + "/deps/yt-dlp.exe",
    };
    for (const QString &c : candidates) {
        if (QFileInfo::exists(c))
            return QDir::toNativeSeparators(c);
    }
    const QString inPath = QStandardPaths::findExecutable(QStringLiteral("yt-dlp"));
    return inPath.isEmpty() ? QString() : inPath;
}

QString vtracer()
{
    const QString base = appDir();
    const QStringList candidates = {
        base + "/vtracer/vtracer.exe",
        base + "/vtracer.exe",
        base + "/deps/vtracer.exe",
    };
    for (const QString &c : candidates) {
        if (QFileInfo::exists(c))
            return QDir::toNativeSeparators(c);
    }
    const QString inPath = QStandardPaths::findExecutable(QStringLiteral("vtracer"));
    return inPath.isEmpty() ? QString() : inPath;
}

QString alley(const QString &override)
{
    if (!override.isEmpty() && QFileInfo::exists(override))
        return QDir::toNativeSeparators(override);
    const QStringList candidates = {
        "C:/Program Files/Resolume Alley/Alley.exe",
        "C:/Program Files/Resolume Arena/Alley.exe",
        "C:/Program Files/Resolume Avenue/Alley.exe",
        "C:/Program Files (x86)/Resolume Alley/Alley.exe",
        "C:/Program Files (x86)/Resolume Arena/Alley.exe",
        "C:/Program Files (x86)/Resolume Avenue/Alley.exe",
    };
    for (const QString &c : candidates) {
        if (QFileInfo::exists(c))
            return QDir::toNativeSeparators(c);
    }
    const QString inPath = QStandardPaths::findExecutable(QStringLiteral("Alley"));
    return inPath.isEmpty() ? QString() : inPath;
}

QString ffmpegDir()
{
    const QString ff = resolve(QStringLiteral("ffmpeg"));
    if (ff.isEmpty())
        return QString();
    return QFileInfo(ff).absolutePath();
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
