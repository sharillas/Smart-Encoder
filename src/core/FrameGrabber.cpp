#include "FrameGrabber.h"

FrameGrabber::FrameGrabber(Mode mode, QObject *parent) : QObject(parent), m_mode(mode) {}

FrameGrabber::~FrameGrabber()
{
    if (m_proc) {
        m_proc->disconnect();
        m_proc->kill();
        m_proc->waitForFinished(1000);
    }
}

void FrameGrabber::setSource(const QString &ffmpeg, const QStringList &inputArgs)
{
    clear();
    m_ffmpeg = ffmpeg;
    m_input = inputArgs;
}

void FrameGrabber::clear()
{
    ++m_generation;
    m_queue.clear();
    if (m_proc) {
        m_proc->disconnect();
        m_proc->kill();
        m_proc->deleteLater();
        m_proc = nullptr;
    }
}

void FrameGrabber::request(double t, int maxHeight, int tag)
{
    if (m_ffmpeg.isEmpty() || m_input.isEmpty())
        return;
    if (m_mode == Mode::Latest)
        m_queue.clear();   // so o mais recente
    m_queue.enqueue({t < 0 ? 0.0 : t, maxHeight, tag});
    if (!m_proc)
        startNext();
}

void FrameGrabber::startNext()
{
    if (m_queue.isEmpty())
        return;
    m_cur = m_queue.dequeue();
    m_procGen = m_generation;

    // -ss antes do -i: salto rapido + descodificacao ate ao frame exato.
    QStringList args = {"-nostdin", "-hide_banner", "-loglevel", "error",
                        "-ss", QString::number(m_cur.t, 'f', 6)};
    args += m_input;
    args += {"-an", "-frames:v", "1",
             "-vf", QStringLiteral("scale=-2:'min(%1,ih)':flags=bilinear").arg(m_cur.h),
             "-f", "image2pipe", "-c:v", "bmp", "pipe:1"};

    m_proc = new QProcess(this);
    m_proc->setProcessChannelMode(QProcess::SeparateChannels);
#ifdef Q_OS_WIN
    m_proc->setCreateProcessArgumentsModifier(
        [](QProcess::CreateProcessArguments *a) { a->flags |= 0x08000000; });
#endif
    connect(m_proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            &FrameGrabber::onFinished);
    connect(m_proc, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart)
            onFinished();
    });
    m_proc->start(m_ffmpeg, args);
}

void FrameGrabber::onFinished()
{
    if (!m_proc)
        return;
    const QByteArray data = m_proc->readAllStandardOutput();
    m_proc->disconnect();
    m_proc->deleteLater();
    m_proc = nullptr;

    if (m_procGen == m_generation) {
        QImage img;
        img.loadFromData(data, "BMP");
        // Imagem nula (ex.: depois do fim) tambem e enviada: o tag/tempo diz qual era.
        emit frameReady(m_cur.t, img, m_cur.tag);
    }
    startNext();
}
