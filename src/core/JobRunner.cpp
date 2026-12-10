#include "JobRunner.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QTextStream>

#include "Settings.h"
#include "Tools.h"

JobRunner::JobRunner(QObject *parent) : QObject(parent) {}

void JobRunner::start(const QString &input, const QString &outputDir, const MediaInfo &info,
                      const QString &codecId, const QString &qualityId,
                      bool isSequence, const QString &seqPattern, int seqStart,
                      const QString &importFps, bool isImage)
{
    m_cancel = false;
    m_audioOk = false;
    m_input = input;
    m_outDir = outputDir;
    m_info = info;
    m_isSeq = isSequence;
    m_seqPattern = seqPattern;
    m_seqStart = seqStart;
    m_importFps = importFps.isEmpty() ? QStringLiteral("60") : importFps;
    m_isImage = isImage;
    m_base = QFileInfo(input).completeBaseName();
    if (m_isSeq) {
        // Nome base sem a numeracao final (frame_0001 -> frame).
        static const QRegularExpression trail(QStringLiteral("[._\\- ]?\\d+$"));
        m_base.remove(trail);
        if (m_base.isEmpty())
            m_base = QStringLiteral("sequencia");
        m_info.hasAudio = false;   // sequencia de imagens nao tem audio
    }
    m_codec = codecId;
    m_quality = Codecs::qualityFromId(qualityId);

    // SVG: vetorizacao de imagem (vtracer). Nao usa ffmpeg nem audio.
    if (m_codec == QLatin1String("svg")) {
        if (!m_isImage) {
            fail(QStringLiteral("SVG so aceita imagens (PNG/JPEG...). "
                                "Para video ou sequencia, escolhe outro codec."));
            return;
        }
        m_svgOut = QDir(outputDir).filePath(m_base + ".svg");
        QDir().mkpath(outputDir);
        startSvg();
        return;
    }
    // Imagem unica com um codec de video -> so a vetorizacao (SVG) faz sentido.
    if (m_isImage) {
        fail(QStringLiteral("Imagem unica: escolhe o codec \"SVG (vetorizar)\" "
                            "para a converter em SVG."));
        return;
    }

    const Settings &cfg = Settings::instance();
    m_ffmpeg = Tools::resolve("ffmpeg", cfg.ffmpegPath());
    m_ffprobe = Tools::resolve("ffprobe", cfg.ffprobePath());
    m_sampleRate = cfg.sampleRate();
    m_bitDepth = cfg.bitDepth();
    m_outFps = cfg.outputFps();
    if (m_outFps == QLatin1String("original"))
        m_outFps.clear();
    m_bits = cfg.outputBits();
    m_range = cfg.colorRange();
    m_cspace = cfg.colorSpace();
    m_deband = cfg.deband();

    if (m_ffmpeg.isEmpty()) {
        fail(QStringLiteral("FFmpeg nao encontrado."));
        return;
    }

    // Codec efetivo (com fallbacks honestos).
    m_effCodec = m_codec;
    m_useNotchNative = false;
    if (m_codec == "notchlc") {
        if (Tools::notchNativeAvailable()) {
            m_useNotchNative = true;   // mantem effCodec = notchlc
            emit log(QStringLiteral("   NotchLC nativo (VfW): encode direto pelo codec da Notch, sem Adobe."));
        } else {
            emit log(QStringLiteral("   NotchLC: codec nativo nao detetado -> fallback ProRes 422 HQ."));
            emit log(QStringLiteral("   (Instala o plugin QuickTime/AVI da Notch para exportar NotchLC.)"));
            m_effCodec = "prores_hq";
        }
    } else if (m_codec == "av2") {
        emit log(QStringLiteral("   AV2 sem encoder no FFmpeg -> fallback AV1."));
        m_effCodec = "av1";
    }

    const CodecInfo *ci = Codecs::find(m_effCodec);
    const QString ext = ci ? ci->ext : QStringLiteral(".mov");
    const QString suf = ci ? ci->suffix : QStringLiteral("out");

    // Regra de ouro: HAP e NotchLC -> sempre .wav separado + video sem audio.
    // Outros codecs: audio embebido por defeito, com opcao de separar.
    m_separateAudio = Codecs::forcesSeparateAudio(m_codec)
                      || (cfg.audioMode() == QLatin1String("separate"));
    if (m_isSeq)
        m_separateAudio = false;   // sequencia de imagens: sem audio, sem .wav

    m_wav = m_separateAudio ? QDir(outputDir).filePath(m_base + ".wav") : QString();
    m_mov = QDir(outputDir).filePath(m_base + "_" + suf + ext);

    QDir().mkpath(outputDir);

    emit log(QStringLiteral(">> %1  [%2]").arg(QFileInfo(input).fileName(), m_effCodec));
    emit log(QStringLiteral("   audio=%1  %2x%3 @%4fps  %5s  | audio: %6")
                 .arg(m_info.hasAudio ? "sim" : "nao")
                 .arg(m_info.width).arg(m_info.height)
                 .arg(m_info.fps, 0, 'f', 0)
                 .arg(m_info.duration > 0 ? QString::number(m_info.duration, 'f', 1) : "?")
                 .arg(m_separateAudio ? QStringLiteral(".wav separado") : QStringLiteral("embebido")));

    if (m_separateAudio)
        startAudio();
    else
        startVideo();
}

void JobRunner::cancel()
{
    m_cancel = true;
    if (!m_proc)
        return;
#ifdef Q_OS_WIN
    // O passo NotchLC corre via cmd.exe (ffmpeg | se_notchlc) -> mata a arvore.
    const qint64 pid = m_proc->processId();
    if (pid > 0)
        QProcess::startDetached(QStringLiteral("taskkill"),
                                {QStringLiteral("/T"), QStringLiteral("/F"),
                                 QStringLiteral("/PID"), QString::number(pid)});
#endif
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

QStringList JobRunner::colorTagArgs() const
{
    // Gama e espaco de cor sao aplicados por TAGGING do stream de saida.
    // (Conversao por filtro -zscale- aborta em fontes sem tags; o tagging
    //  nunca falha e corrige a interpretacao do player.)
    QStringList a;
    if (m_range == QLatin1String("full"))
        a << "-color_range" << "pc";
    else if (m_range == QLatin1String("limited"))
        a << "-color_range" << "tv";
    if (m_cspace == QLatin1String("bt709"))
        a << "-colorspace" << "bt709" << "-color_primaries" << "bt709"
          << "-color_trc" << "bt709";
    return a;
}

QString JobRunner::composeVf(const QString &base) const
{
    // Unico filtro de processamento: gradfun (deband). Robusto em qualquer fonte.
    QStringList f;
    if (m_deband)
        f << QStringLiteral("gradfun=1.2:8");   // reduz banding em degrades
    if (!base.isEmpty())
        f << base;
    return f.join(QLatin1Char(','));
}

QStringList JobRunner::inputArgs() const
{
    // Sequencia de imagens: demuxer image2 com fps de entrada e primeiro numero.
    if (m_isSeq)
        return {"-framerate", m_importFps, "-start_number",
                QString::number(m_seqStart), "-i", m_seqPattern};
    return {"-i", m_input};
}

void JobRunner::startVideo()
{
    // Pipeline NotchLC nativo (VfW) quando aplicavel.
    if (m_useNotchNative) {
        startNotchVideo();
        return;
    }
    // Sequencia TIFF: saida e uma pasta de frames .tiff numerados.
    if (m_effCodec == QLatin1String("tiff_seq")) {
        startTiffSequence();
        return;
    }

    m_step = Step::Video;
    emit log(QStringLiteral("   video -> %1%2")
                 .arg(QFileInfo(m_mov).fileName(),
                      m_separateAudio ? QString() : QStringLiteral("  (audio embebido)")));

    QStringList cargs =
        Codecs::videoArgs(m_effCodec, m_quality, m_info.width, m_info.height, m_info.fps);
    if (cargs.isEmpty()) {
        fail(QStringLiteral("Codec '%1' sem suporte no FFmpeg.").arg(m_effCodec));
        return;
    }

    // Profundidade de cor: substitui o -pix_fmt do codec pela variante pedida.
    const QString pf = Codecs::pixFmtFor(m_effCodec, m_bits);
    const int pfi = cargs.indexOf(QStringLiteral("-pix_fmt"));
    if (!pf.isEmpty() && pfi >= 0 && pfi + 1 < cargs.size())
        cargs[pfi + 1] = pf;

    // Extrai o -vf base do codec (ex.: pad do DXV) para combinar com cor/deband.
    QString baseVf;
    const int vfi = cargs.indexOf(QStringLiteral("-vf"));
    if (vfi >= 0 && vfi + 1 < cargs.size()) {
        baseVf = cargs.at(vfi + 1);
        cargs.removeAt(vfi + 1);
        cargs.removeAt(vfi);
    }
    const QString vf = composeVf(baseVf);

    QStringList args = {"-y"};
    args += inputArgs();
    const bool embed = !m_separateAudio && m_info.hasAudio;
    if (!embed)
        args += "-an";
    if (!vf.isEmpty())
        args += {"-vf", vf};
    args += cargs;
    if (embed) {
        // Audio embebido: AAC em .mp4, PCM em .mov.
        if (m_mov.endsWith(".mp4", Qt::CaseInsensitive))
            args += {"-c:a", "aac", "-b:a", "320k"};
        else
            args += {"-c:a", m_bitDepth, "-ar", m_sampleRate};
    }
    // Tags BT.709 apenas em codecs de video "normais" (ignorado por HAP/DXV).
    if (m_effCodec == QLatin1String("h264") || m_effCodec == QLatin1String("h265")
        || m_effCodec == QLatin1String("av1") || m_effCodec == QLatin1String("prores_hq")
        || m_effCodec == QLatin1String("prores_4444"))
        args += colorTagArgs();
    if (!m_outFps.isEmpty())
        args += {"-r", m_outFps};
    args += {"-progress", "pipe:1", "-nostats", m_mov};

    // Sem passo de audio separado -> o video ocupa toda a barra (0-100).
    beginProcess(args, m_separateAudio ? 50 : 0, m_separateAudio ? 50 : 100);
}

void JobRunner::startTiffSequence()
{
    m_step = Step::Video;
    // m_mov ja foi definido como <outDir>/<base>_tiff (sufixo "tiff", sem extensao):
    // usamo-lo como pasta da sequencia.
    const QString seqDir = m_mov;
    QDir().mkpath(seqDir);
    const QString pattern = QDir(seqDir).filePath(m_base + "_%05d.tiff");

    emit log(QStringLiteral("   video -> %1\\  (sequencia TIFF, um .tiff por frame)")
                 .arg(QFileInfo(seqDir).fileName()));

    const QString pf = Codecs::pixFmtFor(QStringLiteral("tiff_seq"), m_bits);
    QStringList args = {"-y"};
    args += inputArgs();
    args += {"-an", "-c:v", "tiff",
             "-pix_fmt", pf.isEmpty() ? QStringLiteral("rgba") : pf};
    const QString vf = composeVf(QString());
    if (!vf.isEmpty())
        args += {"-vf", vf};
    if (!m_outFps.isEmpty())
        args += {"-r", m_outFps};
    args += {"-progress", "pipe:1", "-nostats", pattern};
    beginProcess(args, m_separateAudio ? 50 : 0, m_separateAudio ? 50 : 100);
}

void JobRunner::startSvg()
{
    const QString vt = Tools::vtracer();
    if (vt.isEmpty()) {
        fail(QStringLiteral("vtracer nao encontrado (vetorizador PNG/JPEG -> SVG). "
                            "Verifica third_party/vtracer no deploy."));
        return;
    }
    m_step = Step::Video;
    emit log(QStringLiteral(">> %1  [SVG]").arg(QFileInfo(m_input).fileName()));
    emit log(QStringLiteral("   vetorizar -> %1").arg(QFileInfo(m_svgOut).fileName()));

    // Qualidade -> detalhe: filter-speckle (px) + color-precision (bits por canal).
    QString fspeckle = QStringLiteral("4"), cprec = QStringLiteral("6");
    if (m_quality == Quality::Normal) { fspeckle = "8"; cprec = "5"; }
    else if (m_quality == Quality::High) { fspeckle = "2"; cprec = "8"; }

    const QStringList args = {"-i", m_input, "-o", m_svgOut,
                              "-m", "spline", "-f", fspeckle, "-p", cprec};

    if (m_proc) {
        m_proc->disconnect();
        m_proc->deleteLater();
    }
    m_proc = new QProcess(this);
    m_proc->setProcessChannelMode(QProcess::MergedChannels);
#ifdef Q_OS_WIN
    m_proc->setCreateProcessArgumentsModifier(
        [](QProcess::CreateProcessArguments *a) { a->flags |= 0x08000000; });
#endif
    connect(m_proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this](int code, QProcess::ExitStatus st) {
                if (m_cancel) {
                    emit finished(false, QStringLiteral("Cancelado."), QString(), QString());
                    return;
                }
                const bool ok = (st == QProcess::NormalExit && code == 0
                                 && QFileInfo::exists(m_svgOut));
                if (ok) {
                    emit progress(100);
                    emit finished(true, QStringLiteral("SVG criado."), QString(), m_svgOut);
                } else {
                    fail(QStringLiteral("vtracer falhou (codigo %1).").arg(code));
                }
            });
    emit progress(5);
    m_proc->start(vt, args);
    if (!m_proc->waitForStarted(5000))
        fail(QStringLiteral("Nao foi possivel iniciar o vtracer."));
}

void JobRunner::startNotchVideo()
{
    m_step = Step::NotchEnc;
    m_basePct = 50;
    m_spanPct = 40;   // audio 0-50, encode 50-90, remux 90-100

    const int W = m_info.width > 0 ? m_info.width : 1920;
    const int H = m_info.height > 0 ? m_info.height : 1080;
    double fps = m_info.fps > 0 ? m_info.fps : 25.0;
    if (!m_outFps.isEmpty())
        fps = m_outFps.toDouble();   // fps de saida (frames sao duplicados/descartados)
    m_fpsN = qRound(fps * 1000.0);
    m_fpsD = 1000;
    m_totalFrames = (m_info.duration > 0 && fps > 0) ? m_info.duration * fps : 0.0;

    m_tmpAvi = QDir(m_outDir).filePath("." + m_base + "_nlc_tmp.avi");
    m_notchBatch = QDir(m_outDir).filePath("." + m_base + "_nlc.cmd");
    QFile::remove(m_tmpAvi);

    const QString helper = Tools::notchHelper();
    emit log(QStringLiteral("   video -> %1  (NotchLC nativo, %2x%3)")
                 .arg(QFileInfo(m_mov).fileName()).arg(W).arg(H));

    // Pipeline num unico shell: ffmpeg decode (BGRA, vflip) | se_notchlc -> AVI.
    // Um pipe de shell e fiavel (o encadeamento de dois QProcess bloqueia no fim).
    QFile bf(m_notchBatch);
    if (!bf.open(QIODevice::WriteOnly | QIODevice::Text)) {
        fail(QStringLiteral("Nao foi possivel criar o script NotchLC."));
        return;
    }
    {
        QTextStream ts(&bf);
        ts << "@echo off\r\n";
        const QString nvf = composeVf(QStringLiteral("vflip"));  // deband/cor + vflip
        ts << '"' << QDir::toNativeSeparators(m_ffmpeg) << '"'
           << " -nostdin -hide_banner";
        if (m_isSeq)
            ts << " -framerate " << m_importFps << " -start_number " << m_seqStart
               << " -i \"" << QDir::toNativeSeparators(m_seqPattern) << "\"";
        else
            ts << " -i \"" << QDir::toNativeSeparators(m_input) << "\"";
        ts << " -an -vf " << nvf << " -pix_fmt rgba";   // o codec NLC1 interpreta como RGBA
        if (!m_outFps.isEmpty())
            ts << " -r " << m_outFps;   // converte o fps antes de alimentar o codec
        ts << " -f rawvideo pipe:1 | "
           << '"' << QDir::toNativeSeparators(helper) << "\" "
           << W << ' ' << H << ' ' << m_fpsN << ' ' << m_fpsD << " 0 "
           << '"' << QDir::toNativeSeparators(m_tmpAvi) << "\"\r\n";
    }
    bf.close();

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
    connect(m_proc, &QProcess::readyReadStandardError, this, &JobRunner::handleStderr);
    connect(m_proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, &JobRunner::procFinished);
    m_proc->start(QStringLiteral("cmd.exe"),
                  {QStringLiteral("/c"), QDir::toNativeSeparators(m_notchBatch)});
}

void JobRunner::startNotchRemux()
{
    m_step = Step::NotchRemux;
    emit log(QStringLiteral("   remux -> %1  (-c copy, sem recompressao)")
                 .arg(QFileInfo(m_mov).fileName()));
    QFile::remove(m_mov);
    const QStringList args = {"-y", "-hide_banner", "-i", m_tmpAvi,
                              "-c", "copy", "-movflags", "+faststart", m_mov};
    beginProcess(args, 90, 10);
}

void JobRunner::cleanupNotch()
{
    if (!m_tmpAvi.isEmpty())
        QFile::remove(m_tmpAvi);
    if (!m_notchBatch.isEmpty())
        QFile::remove(m_notchBatch);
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
    QString data = QString::fromUtf8(m_proc->readAllStandardError());
    data.replace('\r', '\n');
    for (const QString &raw : data.split('\n', Qt::SkipEmptyParts)) {
        const QString line = raw.trimmed();
        if (line.isEmpty())
            continue;
        // No encode NotchLC, as linhas "frame= N" do ffmpeg dao o progresso.
        if (m_step == Step::NotchEnc && line.startsWith(QLatin1String("frame="))) {
            static const QRegularExpression re(QStringLiteral("frame=\\s*(\\d+)"));
            const auto m = re.match(line);
            if (m.hasMatch() && m_totalFrames > 0)
                emitProgress(m.captured(1).toInt() / m_totalFrames);
            continue;   // nao poluir o log com as estatisticas
        }
        emit log(QStringLiteral("     ") + line);
    }
}

void JobRunner::procFinished(int code, QProcess::ExitStatus status)
{
    if (m_cancel) {
        cleanupNotch();
        emit finished(false, QStringLiteral("Cancelado."), m_wav, m_mov);
        return;
    }
    const bool ok = (status == QProcess::NormalExit && code == 0);

    if (m_step == Step::NotchEnc) {
        const bool good = ok && QFileInfo::exists(m_tmpAvi) && QFileInfo(m_tmpAvi).size() > 0;
        if (!good) {
            fail(QStringLiteral("Falha no encode NotchLC nativo (codigo %1).").arg(code));
            cleanupNotch();
            return;
        }
        emitProgress(1.0);
        startNotchRemux();
        return;
    }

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
        if (m_separateAudio)
            emit log(QStringLiteral("   OK: %1  +  %2")
                         .arg(QFileInfo(m_wav).fileName(), QFileInfo(m_mov).fileName()));
        else
            emit log(QStringLiteral("   OK: %1  (audio embebido)").arg(QFileInfo(m_mov).fileName()));
        emit finished(true, QStringLiteral("Concluido."), m_wav, m_mov);
        return;
    }

    if (m_step == Step::NotchRemux) {
        if (!ok || !QFileInfo::exists(m_mov)) {
            fail(QStringLiteral("Falha no remux NotchLC (codigo %1).").arg(code));
            cleanupNotch();
            return;
        }
        cleanupNotch();   // remove AVI temporario + liberta dec/helper
        emit progress(100);
        emit log(QStringLiteral("   OK: %1  +  %2")
                     .arg(QFileInfo(m_wav).fileName(), QFileInfo(m_mov).fileName()));
        emit finished(true, QStringLiteral("Concluido."), m_wav, m_mov);
        return;
    }
}

void JobRunner::fail(const QString &why)
{
    emit log(QStringLiteral("   ! ") + why);
    emit finished(false, why, m_wav, m_mov);
}
