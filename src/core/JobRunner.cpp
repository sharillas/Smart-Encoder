#include "JobRunner.h"

#include <QDir>
#include <QFileInfo>

#include "Probe.h"
#include "Settings.h"
#include "Tools.h"

JobRunner::JobRunner(QObject *parent) : QObject(parent) {}

void JobRunner::start(const QString &input, const QString &outputDir)
{
    m_cancel = false;
    m_audioOk = false;
    m_input = input;
    m_outDir = outputDir;
    m_base = QFileInfo(input).completeBaseName();
    m_wav = QDir(outputDir).filePath(m_base + ".wav");
    m_mov = QDir(outputDir).filePath(m_base + "_notch.mov");

    const Settings &cfg = Settings::instance();
    m_ffmpeg = Tools::resolve("ffmpeg", cfg.ffmpegPath());
    m_ffprobe = Tools::resolve("ffprobe", cfg.ffprobePath());
    m_sampleRate = cfg.sampleRate();
    m_bitDepth = cfg.bitDepth();
    m_notch = cfg.notchProcessor();
    m_notchQuality = cfg.notchQuality();

    if (m_ffmpeg.isEmpty()) {
        fail(QStringLiteral("FFmpeg nao encontrado."));
        return;
    }

    QDir().mkpath(outputDir);

    emit log(QStringLiteral(">> %1").arg(QFileInfo(input).fileName()));
    m_hasAudio = Probe::hasAudio(m_ffprobe, m_ffmpeg, m_input);
    m_duration = Probe::duration(m_ffprobe, m_ffmpeg, m_input);
    emit log(QStringLiteral("   audio=%1  duracao=%2 s")
                 .arg(m_hasAudio ? "sim" : "nao")
                 .arg(m_duration > 0 ? QString::number(m_duration, 'f', 1) : "?"));

    startAudio();
}

void JobRunner::cancel()
{
    m_cancel = true;
    if (m_proc) {
        m_proc->kill();
    }
}

void JobRunner::startAudio()
{
    m_step = Step::Audio;
    emit log(QStringLiteral("   audio -> %1 (%2 @ %3 Hz)")
                 .arg(QFileInfo(m_wav).fileName(), m_bitDepth, m_sampleRate));

    QStringList args;
    if (m_hasAudio) {
        args = {"-y", "-i", m_input, "-vn", "-acodec", m_bitDepth,
                "-ar", m_sampleRate, "-progress", "pipe:1", "-nostats", m_wav};
    } else {
        double d = m_duration > 0 ? m_duration : 1.0;
        args = {"-y", "-f", "lavfi",
                "-i", QStringLiteral("anullsrc=channel_layout=stereo:sample_rate=%1")
                          .arg(m_sampleRate),
                "-t", QString::number(d, 'f', 3),
                "-acodec", m_bitDepth, "-ar", m_sampleRate,
                "-progress", "pipe:1", "-nostats", m_wav};
    }
    beginProcess(args, 0, 50);
}

void JobRunner::startVideo()
{
    m_step = Step::Video;
    emit log(QStringLiteral("   video -> %1").arg(QFileInfo(m_mov).fileName()));

    // Fase 1: fallback seguro em ProRes, SEM audio. (NotchLC real na Fase 3.)
    if (!m_notch.isEmpty()) {
        emit log(QStringLiteral("   (NotchLC Processor configurado - pipeline na Fase 3; "
                                "por agora usa fallback)"));
    } else {
        emit log(QStringLiteral("   NotchLC nao configurado - fallback ProRes (sem audio)"));
    }

    QStringList args = {"-y", "-i", m_input, "-an",
                        "-c:v", "prores_aw", "-profile:v", "3",
                        "-pix_fmt", "yuv422p10le",
                        "-progress", "pipe:1", "-nostats", m_mov};
    beginProcess(args, 50, 50);
}

void JobRunner::beginProcess(const QStringList &args, int basePct, int spanPct)
{
    m_basePct = basePct;
    m_spanPct = spanPct;

    if (m_proc) {
        m_proc->disconnect();
        m_proc->deleteLater();
    }
    m_proc = new QProcess(this);
    m_proc->setProcessChannelMode(QProcess::SeparateChannels);
#ifdef Q_OS_WIN
    m_proc->setCreateProcessArgumentsModifier(
        [](QProcess::CreateProcessArguments *a) { a->flags |= 0x08000000; /*CREATE_NO_WINDOW*/ });
#endif
    connect(m_proc, &QProcess::readyReadStandardOutput, this, &JobRunner::handleStdout);
    connect(m_proc, &QProcess::readyReadStandardError, this, &JobRunner::handleStderr);
    connect(m_proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, &JobRunner::procFinished);

    m_proc->start(m_ffmpeg, args);
}

void JobRunner::emitProgress(double stepFraction)
{
    stepFraction = qBound(0.0, stepFraction, 1.0);
    emit progress(m_basePct + int(stepFraction * m_spanPct));
}

void JobRunner::handleStdout()
{
    const QString data = QString::fromUtf8(m_proc->readAllStandardOutput());
    const QStringList lines = data.split('\n', Qt::SkipEmptyParts);
    for (const QString &raw : lines) {
        const QString line = raw.trimmed();
        if (line.startsWith("out_time_us=") && m_duration > 0) {
            bool ok = false;
            const double us = line.mid(12).toDouble(&ok);
            if (ok)
                emitProgress((us / 1e6) / m_duration);
        }
    }
}

void JobRunner::handleStderr()
{
    const QString data = QString::fromUtf8(m_proc->readAllStandardError());
    for (const QString &raw : data.split('\n', Qt::SkipEmptyParts)) {
        const QString line = raw.trimmed();
        if (!line.isEmpty())
            emit log(QStringLiteral("     ") + line);
    }
}

void JobRunner::procFinished(int code, QProcess::ExitStatus status)
{
    if (m_cancel) {
        emit finished(false, QStringLiteral("Cancelado."), m_wav, m_mov);
        return;
    }
    const bool ok = (status == QProcess::NormalExit && code == 0);

    if (m_step == Step::Audio) {
        if (!ok) {
            fail(QStringLiteral("Falha na extracao de audio (codigo %1).").arg(code));
            return;
        }
        m_audioOk = true;
        emitProgress(1.0);
        startVideo();
        return;
    }

    if (m_step == Step::Video) {
        if (!ok || !QFileInfo::exists(m_mov)) {
            fail(QStringLiteral("Falha na codificacao de video (codigo %1).").arg(code));
            return;
        }
        emit progress(100);
        emit log(QStringLiteral("   OK: %1  +  %2")
                     .arg(QFileInfo(m_wav).fileName(), QFileInfo(m_mov).fileName()));
        emit finished(true, QStringLiteral("Concluido."), m_wav, m_mov);
    }
}

void JobRunner::fail(const QString &why)
{
    emit log(QStringLiteral("   ! ") + why);
    emit finished(false, why, m_wav, m_mov);
}
