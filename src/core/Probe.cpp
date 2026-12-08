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

double parseRate(const QString &r)
{
    // "30000/1001" ou "25/1"
    const int slash = r.indexOf('/');
    if (slash > 0) {
        bool a = false, b = false;
        const double num = r.left(slash).toDouble(&a);
        const double den = r.mid(slash + 1).toDouble(&b);
        if (a && b && den != 0.0)
            return num / den;
    }
    bool ok = false;
    const double v = r.toDouble(&ok);
    return ok ? v : 0.0;
}
}

namespace Probe
{

MediaInfo info(const QString &ffprobe, const QString &ffmpeg, const QString &src)
{
    MediaInfo mi;

    if (!ffprobe.isEmpty()) {
        // Video stream: width,height,r_frame_rate,duration
        const QString v = runCapture(
            ffprobe,
            {"-v", "error", "-select_streams", "v:0", "-show_entries",
             "stream=width,height,r_frame_rate,duration", "-of",
             "default=noprint_wrappers=1", src});
        for (const QString &line : v.split('\n', Qt::SkipEmptyParts)) {
            const QString t = line.trimmed();
            if (t.startsWith("width="))
                mi.width = t.mid(6).toInt();
            else if (t.startsWith("height="))
                mi.height = t.mid(7).toInt();
            else if (t.startsWith("r_frame_rate="))
                mi.fps = parseRate(t.mid(13));
            else if (t.startsWith("duration=") && mi.duration <= 0)
                mi.duration = t.mid(9).toDouble();
        }
        // Duracao do formato (mais fiavel).
        const QString f = runCapture(
            ffprobe, {"-v", "error", "-show_entries", "format=duration",
                      "-of", "default=noprint_wrappers=1:nokey=1", src});
        bool ok = false;
        const double d = f.trimmed().toDouble(&ok);
        if (ok && d > 0)
            mi.duration = d;
        // Audio?
        const QString a = runCapture(
            ffprobe, {"-v", "error", "-select_streams", "a",
                      "-show_entries", "stream=index", "-of", "csv=p=0", src});
        mi.hasAudio = !a.trimmed().isEmpty();
    }

    // Fallback via ffmpeg -i quando faltar algo.
    if ((mi.width == 0 || mi.duration <= 0 || mi.fps == 0.0) && !ffmpeg.isEmpty()) {
        const QString out = runCapture(ffmpeg, {"-i", src});
        if (mi.duration <= 0) {
            static const QRegularExpression re(
                QStringLiteral("Duration:\\s*(\\d+):(\\d+):(\\d+\\.\\d+)"));
            const auto m = re.match(out);
            if (m.hasMatch())
                mi.duration = m.captured(1).toInt() * 3600.0
                              + m.captured(2).toInt() * 60.0
                              + m.captured(3).toDouble();
        }
        if (mi.width == 0) {
            static const QRegularExpression re(
                QStringLiteral("Video:.*?(\\d{2,5})x(\\d{2,5})"));
            const auto m = re.match(out);
            if (m.hasMatch()) {
                mi.width = m.captured(1).toInt();
                mi.height = m.captured(2).toInt();
            }
        }
        if (mi.fps == 0.0) {
            static const QRegularExpression re(
                QStringLiteral("(\\d+(?:\\.\\d+)?)\\s*fps"));
            const auto m = re.match(out);
            if (m.hasMatch())
                mi.fps = m.captured(1).toDouble();
        }
        if (!mi.hasAudio) {
            static const QRegularExpression re(QStringLiteral("Stream #.*Audio:"));
            mi.hasAudio = re.match(out).hasMatch();
        }
    }

    if (mi.fps <= 0.0)
        mi.fps = 25.0;
    return mi;
}

double duration(const QString &ffprobe, const QString &ffmpeg, const QString &src)
{
    return info(ffprobe, ffmpeg, src).duration;
}

bool hasAudio(const QString &ffprobe, const QString &ffmpeg, const QString &src)
{
    return info(ffprobe, ffmpeg, src).hasAudio;
}

}
