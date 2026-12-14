#include "Downloader.h"

#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>

#include "Tools.h"

Downloader::Downloader(QObject *parent) : QObject(parent) {}

void Downloader::start(const QStringList &urls, const QString &outDir, const QString &format,
                       const QString &res)
{
    m_cancel = false;
    m_outputs.clear();
    m_outDir = outDir;

    const QString yt = Tools::ytdlp();
    if (yt.isEmpty()) {
        emit log(QStringLiteral("! yt-dlp não encontrado (deveria estar junto ao Smart Encoder)."));
        emit finished(false, {});
        return;
    }
    if (urls.isEmpty()) {
        emit log(QStringLiteral("! Nenhum URL indicado."));
        emit finished(false, {});
        return;
    }
    QDir().mkpath(outDir);

    QStringList args;
    // Sem --no-warnings: as mensagens de "Retrying" do yt-dlp sao avisos e queremos
    // mostra-las (o aviso repetitivo do runtime JS e filtrado em onStdout).
    args << "--no-playlist" << "--newline" << "--restrict-filenames";
    // Resiliencia: o YouTube corta/expira links temporarios a meio (403/429, timeouts).
    // Repetir com espera crescente em vez de abortar; fragmentos em paralelo quando
    // o formato e fragmentado (HLS/DASH).
    args << "--retries" << "15" << "--fragment-retries" << "15"
         << "--retry-sleep" << "http:exp=1:20" << "--retry-sleep" << "fragment:exp=1:20"
         << "--socket-timeout" << "30" << "--concurrent-fragments" << "4";
    // Runtime de JavaScript (o YouTube exige-o para resolver o desafio dos links;
    // sem ele pode limitar a velocidade ou dar 403). Usado se estiver junto ao yt-dlp.
    const QString deno = QFileInfo(yt).absolutePath() + QStringLiteral("/deno.exe");
    if (QFileInfo::exists(deno))
        args << "--js-runtimes" << ("deno:" + QDir::toNativeSeparators(deno));
    const QString ffdir = Tools::ffmpegDir();
    if (!ffdir.isEmpty())
        args << "--ffmpeg-location" << QDir::toNativeSeparators(ffdir);
    args << "-o" << QDir::toNativeSeparators(outDir + "/%(title).150B_[%(id)s].%(ext)s");

    const bool capped = (res != QLatin1String("max")) && !res.isEmpty();
    const QString vsel = capped ? QStringLiteral("bv*[height<=%1]").arg(res) : QStringLiteral("bv*");
    if (format == QLatin1String("audio")) {
        args << "-x" << "--audio-format" << "wav";
    } else if (format == QLatin1String("video")) {
        args << "-f" << vsel;
    } else {
        // video+audio: limita a altura em ambos quando pedido
        const QString best = capped ? QStringLiteral("b[height<=%1]").arg(res) : QStringLiteral("b");
        args << "-f" << (vsel + "+ba/" + best) << "--merge-output-format" << "mp4";
    }

    // Imprime o titulo no inicio e o caminho final de cada ficheiro (apos merge/move).
    // ATENCAO: --print liga o modo silencioso do yt-dlp, que esconde o progresso;
    // --progress volta a mostra-lo (sem isto a app parecia encravada em "a iniciar").
    args << "--progress" << "--color" << "never";
    args << "--no-simulate"
         << "--print" << "before_dl:>> %(title)s  [%(resolution)s]"
         << "--print" << "after_move:filepath";

    // Video+audio sao duas transferencias (bv* e ba): a barra combina as duas.
    m_parts = (format == QLatin1String("both")) ? 2 : 1;
    m_partsDone = 0;
    m_lastPct = 0.0;
    m_lastLogged = -1;
    m_merging = false;
    m_hint403 = m_hint429 = false;
    args << urls;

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
    connect(m_proc, &QProcess::readyReadStandardOutput, this, &Downloader::onStdout);
    connect(m_proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, &Downloader::onFinished);
    // Se o yt-dlp nem arrancar, o QProcess nao emite finished: sem isto a app
    // ficava para sempre em "a iniciar".
    connect(m_proc, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart)
            return;
        emit log(QStringLiteral("! Não foi possível iniciar o yt-dlp: %1").arg(m_proc->errorString()));
        emit progress(0);
        emit finished(false, m_outputs);
    });

    emit log(QStringLiteral("yt-dlp: a iniciar (%1 URL)...").arg(urls.size()));
    m_proc->start(yt, args);
}

void Downloader::cancel()
{
    m_cancel = true;
    if (!m_proc)
        return;
#ifdef Q_OS_WIN
    const qint64 pid = m_proc->processId();
    if (pid > 0)
        QProcess::startDetached(QStringLiteral("taskkill"),
                                {QStringLiteral("/T"), QStringLiteral("/F"),
                                 QStringLiteral("/PID"), QString::number(pid)});
#endif
    m_proc->kill();
}

void Downloader::onStdout()
{
    QString data = QString::fromUtf8(m_proc->readAllStandardOutput());
    data.replace('\r', '\n');
    // "[download]  42.3% of   44.14MiB at    2.12MiB/s ETA 00:20"
    static const QRegularExpression pct(QStringLiteral(
        "\\[download\\]\\s+(\\d+(?:\\.\\d+)?)%(?:\\s+of\\s+~?\\s*(\\S+))?"
        "(?:.*?\\bat\\s+(\\S+))?(?:.*?\\bETA\\s+(\\S+))?"));
    for (const QString &raw : data.split('\n', Qt::SkipEmptyParts)) {
        const QString line = raw.trimmed();
        if (line.isEmpty())
            continue;
        const auto m = pct.match(line);
        if (m.hasMatch()) {
            const double p = m.captured(1).toDouble();
            // Nova transferencia (ex.: o audio depois do video): o % volta ao inicio.
            if (p + 5.0 < m_lastPct && m_partsDone + 1 < m_parts)
                ++m_partsDone;
            m_lastPct = p;
            const double overall = (m_partsDone * 100.0 + p) / qMax(1, m_parts);
            emit progress(qBound(0, int(overall), 99));
            // No log, uma linha a cada 10% (tamanho, velocidade, tempo restante).
            const int step = int(overall) / 10;
            if (step != m_lastLogged && m.captured(2).size()) {
                m_lastLogged = step;
                const QString part = m_parts > 1 ? (m_partsDone == 0 ? QStringLiteral("vídeo")
                                                                     : QStringLiteral("áudio"))
                                                 : QStringLiteral("ficheiro");
                QString eta = m.captured(4);
                if (eta.isEmpty() || eta == QLatin1String("Unknown"))
                    eta = QStringLiteral("?");
                QString spd = m.captured(3);
                if (spd.isEmpty() || spd == QLatin1String("Unknown"))
                    spd = QStringLiteral("?");
                emit log(QStringLiteral("   %1%  ·  %2 %3  ·  %4  ·  faltam %5")
                             .arg(int(overall), 3).arg(part, m.captured(2), spd, eta));
            }
            if (p >= 100.0 && m_partsDone + 1 >= m_parts && m_parts > 1 && !m_merging) {
                m_merging = true;
                emit log(QStringLiteral("   a juntar vídeo + áudio…"));
            }
            continue;   // nao poluir o log com cada linha de progresso
        }
        // Caminho final impresso pelo --print after_move:filepath?
        if (QFileInfo::exists(line) && QFileInfo(line).isFile()) {
            const QString n = QDir::toNativeSeparators(line);
            if (!m_outputs.contains(n)) {
                m_outputs << n;
                emit log(QStringLiteral("   OK: ") + QFileInfo(line).fileName());
            }
            continue;
        }
        // Aviso do yt-dlp sobre o runtime JS: repetido a cada video, sem acao possivel aqui.
        if (line.contains(QLatin1String("JavaScript runtime"))
            || line.contains(QLatin1String("yt-dlp/wiki/EJS")))
            continue;
        // Erros temporarios do YouTube: explicar em vez de so mostrar o codigo.
        if (line.contains(QLatin1String("HTTP Error 403")) && !m_hint403) {
            m_hint403 = true;
            emit log(QStringLiteral("   ! O YouTube recusou o link temporário (403). O yt-dlp "
                                    "volta a pedir automaticamente; se persistir, tenta outra "
                                    "resolução ou mais tarde."));
        } else if (line.contains(QLatin1String("HTTP Error 429")) && !m_hint429) {
            m_hint429 = true;
            emit log(QStringLiteral("   ! Demasiados pedidos ao YouTube (429): está a limitar "
                                    "esta ligação. Espera uns minutos e tenta de novo."));
        } else if (line.contains(QLatin1String("Retrying"), Qt::CaseInsensitive)) {
            emit log(QStringLiteral("   … ligação interrompida, a tentar de novo"));
            continue;
        }
        if (line.startsWith(QLatin1String(">> "))) {
            // Inicio de um novo video (--print before_dl): o progresso recomeca.
            m_partsDone = 0;
            m_lastPct = 0.0;
            m_lastLogged = -1;
            m_merging = false;
            emit progress(0);
        }
        emit log(QStringLiteral("   ") + line);
    }
}

void Downloader::onFinished(int code, QProcess::ExitStatus status)
{
    const bool ok = !m_cancel && status == QProcess::NormalExit && code == 0;
    if (m_cancel)
        emit log(QStringLiteral("! Download cancelado."));
    else if (!ok)
        emit log(QStringLiteral("! yt-dlp terminou com erro (código %1).").arg(code));
    emit progress(ok ? 100 : 0);
    emit finished(ok, m_outputs);
}
