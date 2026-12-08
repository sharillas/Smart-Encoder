#include "JobRunner.h"

#include <QDir>
#include <QFileInfo>

#include "Settings.h"
#include "Tools.h"

JobRunner::JobRunner(QObject *parent) : QObject(parent) {}

void JobRunner::start(const QString &input, const QString &outputDir, const MediaInfo &info,
                      const QString &codecId, const QString &qualityId)
{
    m_cancel = false;
    m_audioOk = false;
    m_input = input;
    m_outDir = outputDir;
    m_info = info;
    m_base = QFileInfo(input).completeBaseName();
    m_codec = codecId;
    m_quality = Codecs::qualityFromId(qualityId);

    const Settings &cfg = Settings::instance();
    m_ffmpeg = Tools::resolve("ffmpeg", cfg.ffmpegPath());
    m_ffprobe = Tools::resolve("ffprobe", cfg.ffprobePath());
    m_sampleRate = cfg.sampleRate();
    m_bitDepth = cfg.bitDepth();

    if (m_ffmpeg.isEmpty()) {
        fail(QStringLiteral("FFmpeg nao encontrado."));
        return;
    }

    // Codec efetivo (com fallbacks honestos).
    m_effCodec = m_codec;
    const QString notch = cfg.notchProcessor();
    if (m_codec == "notchlc") {
        emit log(QStringLiteral("   NotchLC: encoder proprietario da Notch."));
        if (!notch.isEmpty() && QFileInfo::exists(notch))
            emit log(QStringLiteral("   (APT indicado; pipeline de frames fica para proxima iteracao) -> fallback ProRes 422 HQ"));
        else
            emit log(QStringLiteral("   Sem APT Notch licenciado -> fallback ProRes 422 HQ. Alternativa livre: HAP."));
        m_effCodec = "prores_hq";
    } else if (m_codec == "av2") {
        emit log(QStringLiteral("   AV2 sem encoder no FFmpeg -> fallback AV1."));
        m_effCodec = "av1";
    }

    const CodecInfo *ci = Codecs::find(m_effCodec);
    const QString ext = ci ? ci->ext : QStringLiteral(".mov");
    const QString suf = ci ? ci->suffix : QStringLiteral("out");
    m_wav = QDir(outputDir).filePath(m_base + ".wav");
    m_mov = QDir(outputDir).filePath(m_base + "_" + suf + ext);

    QDir().mkpath(outputDir);

    emit log(QStringLiteral(">> %1  [%2]").arg(QFileInfo(input).fileName(), m_effCodec));
    emit log(QStringLiteral("   audio=%1  %2x%3 @%4fps  %5s")
                 .arg(m_info.hasAudio ? "sim" : "nao")
                 .arg(m_info.width).arg(m_info.height)
                 .arg(m_info.fps, 0, 'f', 0)
                 .arg(m_info.duration > 0 ? QString::number(m_info.duration, 'f', 1) : "?"));

    startAudio();
}

void JobRunner::cancel()
{
    m_cancel = true;
    if (m_proc)
        m_proc->kill();
}

void JobRunner::startAudio()
{
    m_step = Step::Audio;
    emit log(QStringLiteral("   audio -> %1 (%2 @ %3 Hz)")
                 .arg(QFileInfo(m_wav).fileName(), m_bitDepth, m_sampleRate));

    QStringList args;
    if (m_info.hasAudio) {
        args = {"-y", "-i", m_input, "-vn", "-acodec", m_bitDepth,
                "-ar", m_sampleRate, "-progress", "pipe:1", "-nostats", m_wav};
    } else {
        const double d = m_info.duration > 0 ? m_info.duration : 1.0;
        args = {"-y", "-f", "lavfi",
                "-i", QStringLiteral("anullsrc=channel_layout=stereo:sample_rate=%1").arg(m_sampleRate),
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

    const QStringList cargs =
        Codecs::videoArgs(m_effCodec, m_quality, m_info.width, m_info.height, m_info.fps);
    if (cargs.isEmpty()) {
        fail(QStringLiteral("Codec '%1' sem suporte no FFmpeg.").arg(m_effCodec));
        return;
    }

    QStringList args = {"-y", "-i", m_input, "-an"};
    args += cargs;
    args += {"-progress", "pipe:1", "-nostats", m_mov};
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
        [](QProcess::CreateProcessArguments *a) { a->flags |= 0x08000000; });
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
    for (const QString &raw : data.split('\n', Qt::SkipEmptyParts)) {
        const QString line = raw.trimmed();
        if (line.startsWith("out_time_us=") && m_info.duration > 0) {
            bool ok = false;
            const double us = line.mid(12).toDouble(&ok);
            if (ok)
                emitProgress((us / 1e6) / m_info.duration);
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
