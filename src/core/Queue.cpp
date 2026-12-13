#include "Queue.h"

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QMap>
#include <QRegularExpression>

#include "Codecs.h"
#include "JobRunner.h"
#include "Probe.h"
#include "Settings.h"
#include "Tools.h"

Queue::Queue(QObject *parent) : QAbstractTableModel(parent)
{
    m_runner = new JobRunner(this);

    connect(m_runner, &JobRunner::progress, this, [this](int pct) {
        if (m_current < 0 || m_current >= m_jobs.size())
            return;
        m_jobs[m_current].progress = pct;
        const QModelIndex idx = index(m_current, ColProgress);
        emit dataChanged(idx, idx, {ProgressRole, Qt::DisplayRole});
    });

    connect(m_runner, &JobRunner::log, this, &Queue::logLine);

    connect(m_runner, &JobRunner::finished, this,
            [this](bool ok, const QString &msg, const QString &wav, const QString &mov) {
                if (m_current >= 0 && m_current < m_jobs.size()) {
                    m_jobs[m_current].wavOut = wav;
                    m_jobs[m_current].movOut = mov;
                    if (ok) {
                        m_jobs[m_current].progress = 100;
                        setJobState(m_current, JobState::Done, msg);
                        ++m_okCount;
                    } else if (msg.startsWith("Cancelado")) {
                        setJobState(m_current, JobState::Cancelled, msg);
                    } else {
                        setJobState(m_current, JobState::Failed, msg);
                    }
                }
                if (m_stop) {
                    m_running = false;
                    emit runningChanged(false);
                    emit queueFinished(m_okCount, m_jobs.size());
                    return;
                }
                runNext();
            });
}

int Queue::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_jobs.size();
}

int Queue::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : ColumnCount;
}

QString Queue::stateText(const Job &j) const
{
    switch (j.state) {
    case JobState::Pending: return QStringLiteral("Pendente");
    case JobState::Running: return QStringLiteral("A processar");
    case JobState::Done: return QStringLiteral("Concluido");
    case JobState::Failed: return QStringLiteral("Falhou");
    case JobState::Cancelled: return QStringLiteral("Cancelado");
    }
    return {};
}

QVariant Queue::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_jobs.size())
        return {};
    const Job &j = m_jobs.at(index.row());

    switch (role) {
    case Qt::DisplayRole:
        switch (index.column()) {
        case ColName: {
            QString n = itemName(index.row());
            if (j.edit.isActive(j.info.duration))
                n += QStringLiteral("   ✂ %1").arg(fmtTime(j.edit.keptDuration(j.info.duration), false));
            return n;
        }
        case ColState: return stateText(j);
        case ColProgress: return QStringLiteral("%1%").arg(j.progress);
        }
        break;
    case Qt::ToolTipRole: {
        QString tip = j.input;
        if (j.edit.isActive(j.info.duration)) {
            const QVector<Segment> k = j.edit.keep(j.info.duration);
            tip += QStringLiteral("\nEditado: %1 trecho(s), %2 de %3")
                       .arg(k.size())
                       .arg(fmtTime(j.edit.keptDuration(j.info.duration)),
                            fmtTime(j.info.duration));
        }
        if (!j.message.isEmpty())
            tip += "\n" + j.message;
        return tip;
    }
    case ProgressRole:
        return j.progress;
    case StateRole:
        return int(j.state);
    case PathRole:
        return j.input;
    }
    return {};
}

QVariant Queue::headerData(int section, Qt::Orientation o, int role) const
{
    if (o != Qt::Horizontal || role != Qt::DisplayRole)
        return {};
    switch (section) {
    case ColName: return QStringLiteral("FICHEIRO");
    case ColState: return QStringLiteral("ESTADO");
    case ColProgress: return QStringLiteral("PROGRESSO");
    }
    return {};
}

int Queue::addFile(const QString &path)
{
    if (!Tools::isVideoFile(path) || !QFileInfo::exists(path))
        return 0;
    const QString key = QDir::toNativeSeparators(QFileInfo(path).absoluteFilePath()).toLower();
    if (m_seen.contains(key))
        return 0;
    m_seen.append(key);

    Job j;
    j.input = QFileInfo(path).absoluteFilePath();
    // Sonda a media ao adicionar (para a estimativa e para o motor).
    const Settings &cfg = Settings::instance();
    const QString ff = Tools::resolve("ffmpeg", cfg.ffmpegPath());
    const QString fp = Tools::resolve("ffprobe", cfg.ffprobePath());
    if (!ff.isEmpty()) {
        j.info = Probe::info(fp, ff, j.input);
        j.probed = true;
    }

    const int row = m_jobs.size();
    beginInsertRows({}, row, row);
    m_jobs.append(j);
    endInsertRows();
    return 1;
}

int Queue::addPath(const QString &path)
{
    QFileInfo fi(path);
    int added = 0;
    if (fi.isDir()) {
        QDirIterator it(path, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext())
            added += addFile(it.next());
    } else if (fi.isFile()) {
        added += addFile(path);
    }
    return added;
}

namespace
{
const QStringList &imageExts()
{
    static const QStringList e = {".tif", ".tiff", ".png", ".jpg", ".jpeg",
                                  ".bmp", ".tga", ".dpx", ".exr"};
    return e;
}
bool isImageFile(const QString &path)
{
    const QString s = path.toLower();
    for (const QString &e : imageExts())
        if (s.endsWith(e))
            return true;
    return false;
}
}

// Agrupa imagens numeradas por (pasta, prefixo, largura-de-digitos, extensao)
// e cria uma sequencia por grupo (>= 2 frames). Imagens soltas (1 frame) sao ignoradas.
int Queue::addImageSequences(const QStringList &imageFiles)
{
    struct Group { QString dir, prefix, ext; int width = 0; QList<int> nums; QString firstFile; };
    QMap<QString, Group> groups;
    static const QRegularExpression re(QStringLiteral("^(.*?)(\\d+)(\\.[^.]+)$"));

    int added = 0;
    for (const QString &f : imageFiles) {
        const QFileInfo fi(f);
        const auto m = re.match(fi.fileName());
        if (!m.hasMatch()) {
            added += addImageJob(f);   // imagem sem numeracao -> imagem unica
            continue;
        }
        const QString prefix = m.captured(1);
        const QString digits = m.captured(2);
        const QString ext = m.captured(3).toLower();
        const QString dir = fi.absolutePath();
        const QString key = dir.toLower() + "|" + prefix.toLower() + "|"
                            + QString::number(digits.size()) + "|" + ext;
        Group &g = groups[key];
        if (g.nums.isEmpty()) {
            g.dir = dir; g.prefix = prefix; g.ext = m.captured(3);
            g.width = digits.size(); g.firstFile = fi.absoluteFilePath();
        }
        g.nums.append(digits.toInt());
    }

    const Settings &cfg = Settings::instance();
    const QString ff = Tools::resolve("ffmpeg", cfg.ffmpegPath());
    const QString fp = Tools::resolve("ffprobe", cfg.ffprobePath());

    for (Group &g : groups) {
        if (g.nums.size() < 2) {
            added += addImageJob(g.firstFile);   // 1 frame -> imagem unica
            continue;
        }
        std::sort(g.nums.begin(), g.nums.end());
        const int start = g.nums.first();
        const QString pattern = QDir(g.dir).filePath(
            g.prefix + "%0" + QString::number(g.width) + "d" + g.ext);

        const QString seenKey = "seq:" + QDir::toNativeSeparators(pattern).toLower();
        if (m_seen.contains(seenKey))
            continue;
        m_seen.append(seenKey);

        Job j;
        j.isSequence = true;
        j.seqPattern = pattern;
        j.seqStart = start;
        j.seqCount = g.nums.size();
        j.input = g.firstFile;   // para nome base + sondagem de dimensoes
        j.displayName = QStringLiteral("%1%2d%3  (%4 frames)")
                            .arg(g.prefix, "%0" + QString::number(g.width),
                                 g.ext, QString::number(g.nums.size()));

        MediaInfo mi;
        if (!ff.isEmpty()) {
            const MediaInfo probed = Probe::info(fp, ff, g.firstFile);
            mi.width = probed.width;
            mi.height = probed.height;
        }
        double infps = cfg.importFps().toDouble();
        if (infps <= 0)
            infps = 60.0;
        mi.fps = infps;
        mi.hasAudio = false;
        mi.duration = j.seqCount / infps;
        j.info = mi;
        j.probed = true;

        const int row = m_jobs.size();
        beginInsertRows({}, row, row);
        m_jobs.append(j);
        endInsertRows();
        ++added;
    }
    return added;
}

int Queue::addImageJob(const QString &path)
{
    if (!QFileInfo::exists(path))
        return 0;
    const QString abs = QFileInfo(path).absoluteFilePath();
    const QString key = QDir::toNativeSeparators(abs).toLower();
    if (m_seen.contains(key))
        return 0;
    m_seen.append(key);

    Job j;
    j.isImage = true;
    j.input = abs;

    const Settings &cfg = Settings::instance();
    const QString ff = Tools::resolve("ffmpeg", cfg.ffmpegPath());
    const QString fp = Tools::resolve("ffprobe", cfg.ffprobePath());
    MediaInfo mi;
    if (!ff.isEmpty()) {
        const MediaInfo probed = Probe::info(fp, ff, abs);
        mi.width = probed.width;
        mi.height = probed.height;
    }
    mi.hasAudio = false;
    mi.fps = 0.0;
    mi.duration = 0.0;
    j.info = mi;
    j.probed = true;

    const int row = m_jobs.size();
    beginInsertRows({}, row, row);
    m_jobs.append(j);
    endInsertRows();
    return 1;
}

int Queue::addBatch(const QStringList &paths)
{
    int added = 0;
    QStringList looseImages;
    for (const QString &p : paths) {
        const QFileInfo fi(p);
        if (fi.isDir()) {
            // Sequencias de imagens no topo da pasta (saida de render tipica).
            QStringList imgs;
            QDirIterator di(p, QDir::Files);
            while (di.hasNext()) {
                const QString f = di.next();
                if (isImageFile(f))
                    imgs << f;
            }
            added += addImageSequences(imgs);
            // Videos (recursivo).
            QDirIterator vi(p, QDir::Files, QDirIterator::Subdirectories);
            while (vi.hasNext()) {
                const QString f = vi.next();
                if (Tools::isVideoFile(f))
                    added += addFile(f);
            }
        } else if (fi.isFile()) {
            if (Tools::isVideoFile(p))
                added += addFile(p);
            else if (isImageFile(p))
                looseImages << QFileInfo(p).absoluteFilePath();
        }
    }
    added += addImageSequences(looseImages);
    return added;
}

void Queue::clearAll()
{
    if (m_running)
        return;
    beginResetModel();
    m_jobs.clear();
    m_seen.clear();
    endResetModel();
}

int Queue::pendingCount() const
{
    int n = 0;
    for (const Job &j : m_jobs)
        if (j.state == JobState::Pending)
            ++n;
    return n;
}

void Queue::setJobState(int row, JobState st, const QString &msg)
{
    if (row < 0 || row >= m_jobs.size())
        return;
    m_jobs[row].state = st;
    if (!msg.isEmpty())
        m_jobs[row].message = msg;
    const QModelIndex a = index(row, 0);
    const QModelIndex b = index(row, ColumnCount - 1);
    emit dataChanged(a, b, {Qt::DisplayRole, Qt::ToolTipRole, ProgressRole, StateRole});
}

void Queue::start(const QString &outputDir)
{
    if (m_running || m_jobs.isEmpty())
        return;
    m_outDir = outputDir;
    m_codec = Settings::instance().codec();
    m_quality = Settings::instance().quality();
    m_stop = false;
    m_okCount = 0;
    m_current = -1;
    m_running = true;
    emit runningChanged(true);
    runNext();
}

void Queue::runNext()
{
    int next = -1;
    for (int i = m_current + 1; i < m_jobs.size(); ++i) {
        if (m_jobs[i].state == JobState::Pending) {
            next = i;
            break;
        }
    }
    if (next < 0) {
        m_running = false;
        emit runningChanged(false);
        emit overallProgress(m_jobs.size(), m_jobs.size());
        emit queueFinished(m_okCount, m_jobs.size());
        return;
    }
    m_current = next;
    setJobState(m_current, JobState::Running);
    emit overallProgress(m_current, m_jobs.size());
    const Job &cj = m_jobs[m_current];
    const bool edited = cj.edit.isActive(cj.info.duration);
    const QVector<Segment> keep = edited ? cj.edit.keep(cj.info.duration) : QVector<Segment>();
    if (edited && keep.isEmpty()) {
        // Os cortes removem tudo: vazio aqui NAO pode significar "ficheiro inteiro".
        emit logLine(QStringLiteral("! %1: a edição não deixa nada para converter.")
                         .arg(itemName(m_current)));
        setJobState(m_current, JobState::Failed, QStringLiteral("Edição vazia (tudo cortado)."));
        QMetaObject::invokeMethod(this, &Queue::runNext, Qt::QueuedConnection);
        return;
    }
    m_runner->start(cj.input, m_outDir, cj.info, m_codec, m_quality,
                    cj.isSequence, cj.seqPattern, cj.seqStart,
                    Settings::instance().importFps(), cj.isImage, keep);
}

QString Queue::itemName(int row) const
{
    const Job &j = m_jobs.at(row);
    return j.displayName.isEmpty() ? QFileInfo(j.input).fileName() : j.displayName;
}

bool Queue::isEditable(int row) const
{
    if (row < 0 || row >= m_jobs.size())
        return false;
    const Job &j = m_jobs.at(row);
    return !j.isImage && j.info.duration > 0 && j.state != JobState::Running;
}

void Queue::setEdit(int row, const EditList &e)
{
    if (!isEditable(row))
        return;
    m_jobs[row].edit = e;
    // Um item ja convertido volta a ficar pendente para ser refeito com o corte.
    if (m_jobs[row].state != JobState::Pending && !m_running) {
        m_jobs[row].state = JobState::Pending;
        m_jobs[row].progress = 0;
        m_jobs[row].message.clear();
    }
    emit dataChanged(index(row, 0), index(row, ColumnCount - 1),
                     {Qt::DisplayRole, Qt::ToolTipRole, ProgressRole, StateRole});
    emit editChanged(row);
}

void Queue::cancel()
{
    if (!m_running)
        return;
    m_stop = true;
    m_runner->cancel();
}

void Queue::estimate(const QString &codecId, const QString &qualityId,
                     double &audioMB, double &videoMB) const
{
    audioMB = 0.0;
    videoMB = 0.0;

    const Settings &cfg = Settings::instance();
    const QString bd = cfg.bitDepth();
    int bytesPerSample = 3;
    if (bd == "pcm_s16le") bytesPerSample = 2;
    else if (bd == "pcm_s32le") bytesPerSample = 4;
    const double sr = cfg.sampleRate().toDouble();
    const Quality q = Codecs::qualityFromId(qualityId);

    // Codec efetivo para a estimativa (so o AV2 usa fallback; NotchLC/DXV/TIFF tem estimador proprio).
    QString eff = codecId;
    if (codecId == "av2") eff = "av1";

    // fps de saida (afeta o tamanho do video: mais frames = mais dados).
    const QString ofps = cfg.outputFps();
    const bool fpsOverride = (ofps != QLatin1String("original"));

    for (const Job &j : m_jobs) {
        const double dur = j.info.duration > 0 ? j.edit.keptDuration(j.info.duration) : 0.0;
        if (dur <= 0.0)
            continue;
        audioMB += sr * bytesPerSample * 2.0 * dur / 1e6;
        const double fps = fpsOverride ? ofps.toDouble() : j.info.fps;
        const double mbps = Codecs::bitrateMbps(eff, q, j.info.width, j.info.height, fps);
        videoMB += mbps * dur / 8.0;
    }
}
