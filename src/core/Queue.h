#pragma once

#include <QAbstractTableModel>
#include <QList>
#include <QString>

#include "Job.h"

class JobRunner;

// Modelo/fila de jobs. Processa sequencialmente com um JobRunner.
class Queue : public QAbstractTableModel
{
    Q_OBJECT
public:
    enum Roles {
        ProgressRole = Qt::UserRole + 1,
        StateRole,
        PathRole,
    };
    enum Column { ColName = 0, ColState, ColProgress, ColumnCount };

    explicit Queue(QObject *parent = nullptr);

    // --- modelo ---
    int rowCount(const QModelIndex &parent = {}) const override;
    int columnCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QVariant headerData(int section, Qt::Orientation o, int role) const override;

    // --- gestao ---
    int addFile(const QString &path);          // 1 se adicionado, 0 se duplicado/invalido
    int addPath(const QString &path);          // ficheiro ou pasta (recursivo)
    int addBatch(const QStringList &paths);    // videos + sequencias de imagens detetadas
    void clearAll();
    int count() const { return m_jobs.size(); }
    int pendingCount() const;

    bool isRunning() const { return m_running; }

    // --- editor ---
    const Job &jobAt(int row) const { return m_jobs.at(row); }
    bool isEditable(int row) const;            // video/sequencia, nao em processamento
    void setEdit(int row, const EditList &e);
    QString itemName(int row) const;

    // Estimativa total (MB) de audio e video para um codec/qualidade.
    void estimate(const QString &codecId, const QString &qualityId,
                  double &audioMB, double &videoMB) const;

public slots:
    void start(const QString &outputDir);
    void cancel();

signals:
    void runningChanged(bool running);
    void logLine(const QString &line);
    void overallProgress(int done, int total);
    void queueFinished(int ok, int total);
    void editChanged(int row);

private:
    void runNext();
    void setJobState(int row, JobState st, const QString &msg = {});
    QString stateText(const Job &j) const;
    // Agrupa ficheiros de imagem numerados em sequencias e adiciona-as. Devolve nº adicionado.
    int addImageSequences(const QStringList &imageFiles);
    // Adiciona uma imagem unica como job (para vetorizar -> SVG). 1 se adicionado.
    int addImageJob(const QString &path);

    QList<Job> m_jobs;
    QList<QString> m_seen;         // normalizados, para dedup
    JobRunner *m_runner = nullptr;
    QString m_outDir;
    QString m_codec;
    QString m_quality;
    int m_current = -1;
    bool m_running = false;
    bool m_stop = false;
    int m_okCount = 0;
};
