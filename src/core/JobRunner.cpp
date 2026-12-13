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
                      const QString &importFps, bool isImage, const QVector<Segment> &keep)
{
    // Editor: janela lida + trechos relativos. A duracao passa a ser a final
    // (progresso, frames do NotchLC e silencio do .wav usam-na).
    m_edited = !keep.isEmpty() && !isImage;
    m_rel.clear();
    m_segStart = m_segLen = 0.0;
    const double origDuration = info.duration;
    if (m_edited) {
        m_segStart = keep.first().a;
        m_segLen = keep.last().b - m_segStart;
        for (const Segment &s : keep)
            m_rel.append({s.a - m_segStart, s.b - m_segStart});
    }
    m_cancel = false;
    m_audioOk = false;
    m_input = input;
    m_outDir = outputDir;
    m_info = info;
    if (m_edited) {
        double kept = 0.0;
        for (const Segment &s : m_rel)
            kept += s.length();
        m_info.duration = kept;
    }
    m_isSeq = isSequence;
    m_seqPattern = seqPattern;
    m_seqStart = seqStart;
    m_importFps = importFps.isEmpty() ? QStringLiteral("60") : importFps;
    m_isImage = isImage;
    m_halfFrame = m_vSeek = m_vOff = 0.0;
    m_embedCut = false;
    if (m_edited) {
        const double fps = m_isSeq ? m_importFps.toDouble() : m_info.fps;
        m_halfFrame = fps > 0 ? 0.5 / fps : 0.0;
        m_vSeek = std::max(0.0, m_segStart - m_halfFrame);
        m_vOff = m_segStart - m_vSeek;
    }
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
                                "Para vídeo ou sequência, escolhe outro codec."));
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
        fail(QStringLiteral("FFmpeg não encontrado."));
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
            emit log(QStringLiteral("   NotchLC: codec nativo não detetado -> fallback ProRes 422 HQ."));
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
    emit log(QStringLiteral("   áudio=%1  %2x%3 @%4fps  %5s  | áudio: %6")
                 .arg(m_info.hasAudio ? "sim" : "nao")
                 .arg(m_info.width).arg(m_info.height)
                 .arg(m_info.fps, 0, 'f', 0)
                 .arg(m_info.duration > 0 ? QString::number(m_info.duration, 'f', 1) : "?")
                 .arg(m_separateAudio ? QStringLiteral(".wav separado") : QStringLiteral("embebido")));
    if (m_edited)
        emit log(QStringLiteral("   ✂ editado: %1 trecho(s) · %2 de %3  (de %4 a %5)")
                     .arg(m_rel.size())
                     .arg(fmtTime(m_info.duration), fmtTime(origDuration),
                          fmtTime(m_segStart), fmtTime(m_segStart + m_segLen)));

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
    emit log(QStringLiteral("   áudio -> %1 (%2 @ %3 Hz)")
                 .arg(QFileInfo(m_wav).fileName(), m_bitDepth, m_sampleRate));

    QStringList args;
    if (m_info.hasAudio) {
        args = {"-y"};
        args += seekArgs(false);
        args += {"-i", m_input, "-vn"};
        const QString g = audioGraph(0.0, false);
        if (!g.isEmpty())
            args += {"-filter_complex", g, "-map", "[aout]"};
        args += {"-acodec", m_bitDepth, "-ar", m_sampleRate,
                 "-progress", "pipe:1", "-nostats", m_wav};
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
    const QString sel = selectFilter();   // cortes no meio: primeiro, antes de qualquer filtro
    if (!sel.isEmpty())
        f << sel;
    if (m_deband)
        f << QStringLiteral("gradfun=1.2:8");   // reduz banding em degrades
    if (!base.isEmpty())
        f << base;
    return f.join(QLatin1Char(','));
}

QStringList JobRunner::inputArgs() const
{
    QStringList a = seekArgs(true);
    // Sequencia de imagens: demuxer image2 com fps de entrada e primeiro numero.
    if (m_isSeq)
        a += {"-framerate", m_importFps, "-start_number",
              QString::number(m_seqStart), "-i", m_seqPattern};
    else
        a += {"-i", m_input};
    return a;
}

static QString num(double v) { return QString::number(v, 'f', 6); }

QStringList JobRunner::seekArgs(bool forVideo) const
{
    // -ss/-t ANTES do -i: o ffmpeg salta direto para perto do ponto e descodifica
    // ate ao frame exato (exato porque recodificamos). O tempo de saida comeca em 0.
    // Video: meio frame antes do IN, para o frame que comeca no IN nao se perder
    // por arredondamento. Audio: exatamente no IN.
    if (!m_edited)
        return {};
    const double ss = forVideo ? m_vSeek : m_segStart;
    // Video: fim a meio entre o ultimo frame mantido e o frame do OUT.
    // (Com audio embebido o -t vale para os dois: vai ate ao fim exato e o
    //  select corta o video.)
    const double end = m_segStart + m_segLen - (forVideo && !m_embedCut ? m_halfFrame : 0.0);
    QStringList a;
    if (ss > 0.0005)
        a += {"-ss", num(ss)};
    a += {"-t", num(end - ss)};
    return a;
}

QString JobRunner::selectFilter() const
{
    if (!m_edited || (m_rel.size() <= 1 && !m_embedCut))
        return {};
    // Mantem os frames de cada trecho [a, b) e renumera os timestamps. O frame que
    // comeca em a tem t = a + m_vOff; os limites ficam a meio entre frames para nao
    // dependerem de igualdades em virgula flutuante.
    // Entre aspas simples as virgulas nao separam filtros.
    const double sh = m_vOff - m_halfFrame;
    QStringList parts;
    for (const Segment &s : m_rel)
        parts << QStringLiteral("gte(t,%1)*lt(t,%2)").arg(num(s.a + sh), num(s.b + sh));
    return QStringLiteral("select='%1',setpts=N/FRAME_RATE/TB").arg(parts.join('+'));
}

QString JobRunner::audioGraph(double offset, bool force) const
{
    if (!m_edited || !m_info.hasAudio || (m_rel.size() <= 1 && !force))
        return {};
    // atrim e exato a amostra (o aselect so corta em blocos de ~1024 amostras).
    QStringList g;
    QString labels;
    for (int i = 0; i < m_rel.size(); ++i) {
        g << QStringLiteral("[0:a:0]atrim=start=%1:end=%2,asetpts=PTS-STARTPTS[s%3]")
                 .arg(num(m_rel[i].a + offset), num(m_rel[i].b + offset)).arg(i);
        labels += QStringLiteral("[s%1]").arg(i);
    }
    if (m_rel.size() == 1)
        return g.first().replace(QStringLiteral("[s0]"), QStringLiteral("[aout]"));
    return g.join(';') + QStringLiteral(";%1concat=n=%2:v=0:a=1[aout]")
                             .arg(labels).arg(m_rel.size());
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
    emit log(QStringLiteral("   vídeo -> %1%2")
                 .arg(QFileInfo(m_mov).fileName(),
                      m_separateAudio ? QString() : QStringLiteral("  (áudio embebido)")));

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
    const bool embed = !m_separateAudio && m_info.hasAudio;
    m_embedCut = embed && m_edited;   // afeta seekArgs/selectFilter abaixo
    const QString vf = composeVf(baseVf);

    QStringList args = {"-y"};
    args += inputArgs();
    if (!embed)
        args += "-an";
    if (!vf.isEmpty())
        args += {"-vf", vf};
    if (embed) {
        // O input foi lido meio frame antes do IN (por causa do video): o audio
        // passa sempre pelo atrim para comecar exatamente no IN.
        const QString g = audioGraph(m_vOff, true);
        if (!g.isEmpty())   // audio pelo grafo, video pelo -vf
            args += {"-filter_complex", g, "-map", "0:v:0", "-map", "[aout]"};
    }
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

    emit log(QStringLiteral("   vídeo -> %1\\  (sequência TIFF, um .tiff por frame)")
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
        fail(QStringLiteral("vtracer não encontrado (vetorizador PNG/JPEG -> SVG). "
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
                    fail(QStringLiteral("vtracer falhou (código %1).").arg(code));
                }
            });
    emit progress(5);
    m_proc->start(vt, args);
    if (!m_proc->waitForStarted(5000))
        fail(QStringLiteral("Não foi possível iniciar o vtracer."));
}

void JobRunner::startNotchVideo()
{
    m_step = Step::NotchEnc;
    m_basePct = 50;
    m_spanPct = 50;   // audio 0-50, encode 50-100 (o helper escreve o .mov final)

    const int W = m_info.width > 0 ? m_info.width : 1920;
    const int H = m_info.height > 0 ? m_info.height : 1080;
    double fps = m_info.fps > 0 ? m_info.fps : 25.0;
    if (!m_outFps.isEmpty())
        fps = m_outFps.toDouble();   // fps de saida (frames sao duplicados/descartados)
    m_fpsN = qRound(fps * 1000.0);
    m_fpsD = 1000;
    m_totalFrames = (m_info.duration > 0 && fps > 0) ? m_info.duration * fps : 0.0;

    // O helper escreve diretamente o .mov final (64 bits, sem limite de 4 GB).
    // Antes passava por um AVI temporario (VfW AVIFile, 32 bits) que acima de
    // 4 GB se corrompia em silencio -> .mov cinzento no Pixera.
    m_notchBatch = QDir(m_outDir).filePath("." + m_base + "_nlc.cmd");
    QFile::remove(m_mov);
    QFile::remove(QDir(m_outDir).filePath("." + m_base + "_nlc_tmp.avi"));   // restos de versoes antigas

    const QString helper = Tools::notchHelper();
    emit log(QStringLiteral("   vídeo -> %1  (NotchLC nativo, %2x%3)")
                 .arg(QFileInfo(m_mov).fileName()).arg(W).arg(H));

    // Pipeline num unico shell: ffmpeg decode (RGBA, vflip) | se_notchlc -> .mov.
    // Um pipe de shell e fiavel (o encadeamento de dois QProcess bloqueia no fim).
    QFile bf(m_notchBatch);
    if (!bf.open(QIODevice::WriteOnly | QIODevice::Text)) {
        fail(QStringLiteral("Não foi possível criar o script NotchLC."));
        return;
    }
    {
        QTextStream ts(&bf);
        ts << "@echo off\r\n";
        ts << "chcp 65001 >nul\r\n";   // o script e UTF-8: caminhos com acentos
        const QString nvf = composeVf(QStringLiteral("vflip"));  // deband/cor + vflip
        ts << '"' << QDir::toNativeSeparators(m_ffmpeg) << '"'
           << " -nostdin -hide_banner";
        const QStringList seek = seekArgs(true);         // editor: -ss/-t (so numeros)
        if (!seek.isEmpty())
            ts << ' ' << seek.join(QLatin1Char(' '));
        // Num .cmd "%" e expandido (%0 = nome do script): escapar como %% em caminhos
        // (ex.: o padrao frame_%04d.tiff de uma sequencia ficava estragado).
        auto bat = [](const QString &s) {
            return QDir::toNativeSeparators(s).replace(QLatin1Char('%'), QStringLiteral("%%"));
        };
        if (m_isSeq)
            ts << " -framerate " << m_importFps << " -start_number " << m_seqStart
               << " -i \"" << bat(m_seqPattern) << "\"";
        else
            ts << " -i \"" << bat(m_input) << "\"";
        // Entre aspas: o select do editor tem virgulas e aspas simples.
        ts << " -an -vf \"" << nvf << "\" -pix_fmt rgba";   // o codec NLC1 interpreta como RGBA
        if (!m_outFps.isEmpty())
            ts << " -r " << m_outFps;   // converte o fps antes de alimentar o codec
        ts << " -f rawvideo pipe:1 | "
           << '"' << QDir::toNativeSeparators(helper) << "\" "
           << W << ' ' << H << ' ' << m_fpsN << ' ' << m_fpsD << " 0 "
           << '"' << bat(m_mov) << "\"\r\n";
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

void JobRunner::cleanupNotch()
{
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
        const bool good = ok && QFileInfo::exists(m_mov) && QFileInfo(m_mov).size() > 0;
        cleanupNotch();
        if (!good) {
            // 12 = erro de escrita no helper (disco cheio?); o .mov parcial ja foi apagado.
            fail(code == 12
                     ? QStringLiteral("Falha a escrever o NotchLC (disco cheio?).")
                     : QStringLiteral("Falha no encode NotchLC nativo (código %1).").arg(code));
            return;
        }
        emit progress(100);
        emit log(QStringLiteral("   OK: %1  +  %2")
                     .arg(QFileInfo(m_wav).fileName(), QFileInfo(m_mov).fileName()));
        emit finished(true, QStringLiteral("Concluido."), m_wav, m_mov);
        return;
    }

    if (m_step == Step::Audio) {
        if (!ok) {
            fail(QStringLiteral("Falha na extração de áudio (código %1).").arg(code));
            return;
        }
        m_audioOk = true;
        emitProgress(1.0);
        startVideo();
        return;
    }

    if (m_step == Step::Video) {
        if (!ok || !QFileInfo::exists(m_mov)) {
            fail(QStringLiteral("Falha na codificação de vídeo (código %1).").arg(code));
            return;
        }
        emit progress(100);
        if (m_separateAudio)
            emit log(QStringLiteral("   OK: %1  +  %2")
                         .arg(QFileInfo(m_wav).fileName(), QFileInfo(m_mov).fileName()));
        else
            emit log(QStringLiteral("   OK: %1  (áudio embebido)").arg(QFileInfo(m_mov).fileName()));
        emit finished(true, QStringLiteral("Concluido."), m_wav, m_mov);
        return;
    }
}

void JobRunner::fail(const QString &why)
{
    emit log(QStringLiteral("   ! ") + why);
    emit finished(false, why, m_wav, m_mov);
}
