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
        emit log(QStringLiteral("! yt-dlp nao encontrado (deveria estar junto ao Smart Encoder)."));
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
    args << "--no-playlist" << "--newline" << "--no-warnings" << "--restrict-filenames";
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

    // Imprime o caminho final de cada ficheiro (apos merge/move).
    args << "--no-simulate" << "--print" << "after_move:filepath";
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
    static const QRegularExpression pct(QStringLiteral("\\[download\\]\\s+(\\d+(?:\\.\\d+)?)%"));
    for (const QString &raw : data.split('\n', Qt::SkipEmptyParts)) {
        const QString line = raw.trimmed();
        if (line.isEmpty())
            continue;
        const auto m = pct.match(line);
        if (m.hasMatch()) {
            emit progress(int(m.captured(1).toDouble()));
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
        emit log(QStringLiteral("   ") + line);
    }
}

void Downloader::onFinished(int code, QProcess::ExitStatus status)
{
    const bool ok = !m_cancel && status == QProcess::NormalExit && code == 0;
    if (m_cancel)
        emit log(QStringLiteral("! Download cancelado."));
    else if (!ok)
        emit log(QStringLiteral("! yt-dlp terminou com erro (codigo %1).").arg(code));
    emit progress(ok ? 100 : 0);
    emit finished(ok, m_outputs);
}
