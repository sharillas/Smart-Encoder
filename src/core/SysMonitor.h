#pragma once

#include <QObject>

class QTimer;

// Monitor de utilizacao de CPU, RAM e GPU (Windows). Emite amostras
// periodicas. gpuPct = -1 quando o contador de GPU nao esta disponivel.
class SysMonitor : public QObject
{
    Q_OBJECT
public:
    explicit SysMonitor(QObject *parent = nullptr);
    ~SysMonitor() override;

    void start(int intervalMs = 1500);

signals:
    void sample(int cpuPct, int ramPct, int gpuPct);

private:
    void tick();

    QTimer *m_timer = nullptr;
    struct Priv;
    Priv *d = nullptr;
};
