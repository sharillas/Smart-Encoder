#pragma once

#include <QImage>
#include <QObject>
#include <QProcess>
#include <QQueue>
#include <QStringList>

// Extrai frames de um video com o ffmpeg (processo em segundo plano).
//  - Latest: so interessa o ultimo pedido (pre-visualizacao ao arrastar).
//  - Fifo:   todos os pedidos por ordem (miniaturas da timeline).
class FrameGrabber : public QObject
{
    Q_OBJECT
public:
    enum class Mode { Latest, Fifo };
    explicit FrameGrabber(Mode mode, QObject *parent = nullptr);
    ~FrameGrabber() override;

    // inputArgs: "-i ficheiro" ou "-framerate N -start_number S -i padrao".
    void setSource(const QString &ffmpeg, const QStringList &inputArgs);
    void request(double t, int maxHeight, int tag = 0);
    void clear();          // esquece pedidos pendentes e o processo em curso

signals:
    void frameReady(double t, const QImage &img, int tag);

private:
    struct Req { double t; int h; int tag; };
    void startNext();
    void onFinished();

    Mode m_mode;
    QString m_ffmpeg;
    QStringList m_input;
    QQueue<Req> m_queue;
    QProcess *m_proc = nullptr;
    Req m_cur{0, 0, 0};
    quint64 m_generation = 0;   // invalida resultados de uma fonte anterior
    quint64 m_procGen = 0;
};
