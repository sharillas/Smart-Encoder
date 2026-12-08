#include "Probe.h"

#include <QProcess>
#include <QRegularExpression>
#include <QStringList>

namespace
{
QString runCapture(const QString &prog, const QStringList &args, int timeoutMs = 20000)
{
    if (prog.isEmpty())
        return QString();
    QProcess p;
    p.setProcessChannelMode(QProcess::MergedChannels);
    p.start(prog, args);
    if (!p.waitForStarted(5000))
        return QString();
    if (!p.waitForFinished(timeoutMs)) {
        p.kill();
        p.waitForFinished(2000);
    }
    return QString::fromUtf8(p.readAll());
}
}

namespace Probe
{

double duration(const QString &ffprobe, const QString &ffmpeg, const QString &src)
{
    if (!ffprobe.isEmpty()) {
        const QString out = runCapture(
            ffprobe,
            {"-v", "error", "-show_entries", "format=duration",
             "-of", "default=noprint_wrappers=1:nokey=1", src});
        bool ok = false;
        const double d = out.trimmed().toDouble(&ok);
        if (ok && d > 0)
            return d;
    }
    if (!ffmpeg.isEmpty()) {
        const QString out = runCapture(ffmpeg, {"-i", src});
        static const QRegularExpression re(
            QStringLiteral("Duration:\\s*(\\d+):(\\d+):(\\d+\\.\\d+)"));
        const auto m = re.match(out);
        if (m.hasMatch()) {
            return m.captured(1).toInt() * 3600.0
                   + m.captured(2).toInt() * 60.0
                   + m.captured(3).toDouble();
        }
    }
    return -1.0;
}

bool hasAudio(const QString &ffprobe, const QString &ffmpeg, const QString &src)
{
    if (!ffprobe.isEmpty()) {
        const QString out = runCapture(
            ffprobe,
            {"-v", "error", "-select_streams", "a",
             "-show_entries", "stream=index", "-of", "csv=p=0", src});
        return !out.trimmed().isEmpty();
    }
    if (!ffmpeg.isEmpty()) {
        const QString out = runCapture(ffmpeg, {"-i", src});
        static const QRegularExpression re(
            QStringLiteral("Stream #.*Audio:"));
        return re.match(out).hasMatch();
    }
    return false;
}

}
