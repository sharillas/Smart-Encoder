#include "Queue.h"

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>

#include "JobRunner.h"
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
        case ColName: return QFileInfo(j.input).fileName();
        case ColState: return stateText(j);
        case ColProgress: return QStringLiteral("%1%").arg(j.progress);
        }
        break;
    case Qt::ToolTipRole:
        return j.input + (j.message.isEmpty() ? QString() : "\n" + j.message);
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
    const int row = m_jobs.size();
    beginInsertRows({}, row, row);
    Job j;
    j.input = QFileInfo(path).absoluteFilePath();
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
    m_runner->start(m_jobs[m_current].input, m_outDir);
}

void Queue::cancel()
{
    if (!m_running)
        return;
    m_stop = true;
    m_runner->cancel();
}
