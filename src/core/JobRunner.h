#pragma once

#include <QObject>
#include <QProcess>
#include <QString>

#include "Codecs.h"
#include "Probe.h"

// Executa UM job: extrai o audio (.wav) e codifica o video no codec escolhido,
// de forma assincrona, com progresso e logs. Cancelavel.
class JobRunner : public QObject
{
    Q_OBJECT
public:
    explicit JobRunner(QObject *parent = nullptr);

    void start(const QString &input, const QString &outputDir, const MediaInfo &info,
               const QString &codecId, const QString &qualityId);
    void cancel();
    bool isRunning() const { return m_proc != nullptr; }

signals:
    void progress(int pct);
    void log(const QString &line);
    void finished(bool ok, const QString &message, const QString &wav, const QString &mov);

private:
    enum class Step { Idle, Audio, Video };

    void startAudio();
    void startVideo();
    void beginProcess(const QStringList &args, int basePct, int spanPct);
    void handleStdout();
    void handleStderr();
    void procFinished(int code, QProcess::ExitStatus status);
    void fail(const QString &why);
    void emitProgress(double stepFraction);

    QProcess *m_proc = nullptr;
    Step m_step = Step::Idle;

    QString m_ffmpeg, m_ffprobe;
    QString m_input, m_outDir, m_base, m_wav, m_mov;
    QString m_sampleRate, m_bitDepth;
    QString m_codec, m_effCodec;
    Quality m_quality = Quality::Medium;
    MediaInfo m_info;

    bool m_cancel = false;
    bool m_audioOk = false;

    int m_basePct = 0;
    int m_spanPct = 50;
};
