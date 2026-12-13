#pragma once

#include <QObject>
#include <QProcess>
#include <QString>

#include <QVector>

#include "Codecs.h"
#include "EditList.h"
#include "Probe.h"

// Executa UM job: extrai o audio (.wav) e codifica o video no codec escolhido,
// de forma assincrona, com progresso e logs. Cancelavel.
class JobRunner : public QObject
{
    Q_OBJECT
public:
    explicit JobRunner(QObject *parent = nullptr);

    void start(const QString &input, const QString &outputDir, const MediaInfo &info,
               const QString &codecId, const QString &qualityId,
               bool isSequence = false, const QString &seqPattern = {},
               int seqStart = 0, const QString &importFps = {}, bool isImage = false,
               const QVector<Segment> &keep = {});   // vazio = ficheiro inteiro
    void cancel();
    bool isRunning() const { return m_proc != nullptr; }

signals:
    void progress(int pct);
    void log(const QString &line);
    void finished(bool ok, const QString &message, const QString &wav, const QString &mov);

private:
    enum class Step { Idle, Audio, Video, NotchEnc };

    void startAudio();
    void startVideo();
    void startNotchVideo();            // pipeline NotchLC nativo (VfW -> .mov direto)
    void cleanupNotch();
    void startTiffSequence();          // exporta video -> pasta de .tiff numerados
    void startSvg();                   // vetoriza imagem -> .svg (vtracer)
    QStringList colorTagArgs() const;  // tags de gama/espaco de cor (ou vazio)
    QString composeVf(const QString &base) const;  // deband (+ filtro base) juntos
    QStringList inputArgs() const;     // [-ss/-t] + (-i ficheiro  OU  -framerate/-start_number/-i padrao)
    // -ss <inicio> -t <dur> quando ha edicao (entrada rapida e exata). O video
    // entra meio frame antes (para apanhar o frame do ponto de corte), o audio exato.
    QStringList seekArgs(bool forVideo) const;
    QString selectFilter() const;      // select=... para cortes no meio (vazio se 1 trecho)
    // atrim(+concat) com os trechos. offset = desvio do inicio lido face ao ponto IN.
    // force: gera mesmo com 1 trecho (audio embebido lido com o desvio do video).
    QString audioGraph(double offset, bool force) const;
    void beginProcess(const QStringList &args, int basePct, int spanPct);
    void handleStdout();
    void handleStderr();
    void procFinished(int code, QProcess::ExitStatus status);
    void fail(const QString &why);
    void emitProgress(double stepFraction);

    QProcess *m_proc = nullptr;        // processo ffmpeg / shell (audio / video / NotchLC / remux)
    Step m_step = Step::Idle;

    QString m_ffmpeg, m_ffprobe;
    QString m_input, m_outDir, m_base, m_wav, m_mov;
    QString m_sampleRate, m_bitDepth;
    QString m_outFps;                  // vazio = manter fps original
    QString m_bits, m_range, m_cspace; // profundidade / gama / espaco de cor
    bool m_deband = false;             // reduzir banding (gradfun)
    bool m_isSeq = false;              // input e sequencia de imagens numeradas
    QString m_seqPattern;              // padrao ffmpeg da sequencia
    int m_seqStart = 0;                // primeiro numero
    QString m_importFps;               // fps de entrada da sequencia
    bool m_isImage = false;            // input e uma imagem unica (vetorizar -> SVG)
    QString m_svgOut;                  // caminho do .svg de saida
    QString m_codec, m_effCodec;
    Quality m_quality = Quality::Medium;
    MediaInfo m_info;

    // Editor: trechos a manter. m_seg* e a janela lida (-ss/-t); m_rel sao os
    // trechos relativos a essa janela (o ffmpeg poe o tempo a 0 no -ss).
    bool m_edited = false;
    double m_segStart = 0.0, m_segLen = 0.0;
    QVector<Segment> m_rel;            // relativos a m_segStart
    double m_vSeek = 0.0;              // inicio lido para o video (m_segStart - meio frame)
    double m_vOff = 0.0;               // m_segStart - m_vSeek
    double m_halfFrame = 0.0;          // 0.5 / fps
    bool m_embedCut = false;           // edicao + audio embebido (um so input para os dois)

    bool m_cancel = false;
    bool m_audioOk = false;
    bool m_separateAudio = true;       // .wav separado (true) ou audio embebido (false)

    // Pipeline NotchLC nativo.
    bool m_useNotchNative = false;
    QString m_notchBatch;
    int m_fpsN = 25, m_fpsD = 1;
    double m_totalFrames = 0.0;

    int m_basePct = 0;
    int m_spanPct = 50;
};
