#pragma once

#include <QObject>
#include <QProcess>
#include <QString>
#include <QStringList>

// Download de video/audio de YouTube/Vimeo/Instagram/etc. via yt-dlp,
// usando o ffmpeg embutido para merge/extracao. Assincrono, com progresso.
class Downloader : public QObject
{
    Q_OBJECT
public:
    explicit Downloader(QObject *parent = nullptr);

    // format: "both" (video+audio .mp4) | "audio" (.wav) | "video" (so video)
    // res: "max" | "2160" | "1440" | "1080" | "720" | "480" (altura maxima)
    void start(const QStringList &urls, const QString &outDir, const QString &format,
               const QString &res = QStringLiteral("max"));
    void cancel();
    bool isRunning() const { return m_proc != nullptr; }

signals:
    void progress(int pct);
    void log(const QString &line);
    void finished(bool ok, const QStringList &files);

private:
    void onStdout();
    void onFinished(int code, QProcess::ExitStatus status);

    QProcess *m_proc = nullptr;
    QStringList m_outputs;
    QString m_outDir;
    bool m_cancel = false;

    // Progresso global: video+audio sao duas transferencias seguidas.
    int m_parts = 1, m_partsDone = 0;
    double m_lastPct = 0.0;
    int m_lastLogged = -1;
    bool m_merging = false;
    bool m_hint403 = false, m_hint429 = false;   // explicacao mostrada uma vez
};
