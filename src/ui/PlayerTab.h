#pragma once

#include <QWidget>

struct mpv_handle;
struct MpvApi;
class QComboBox;
class QLabel;
class QPushButton;
class QSlider;
class QStackedLayout;
class Queue;

// Superficie nativa onde o mpv desenha (opcao "wid").
class MpvSurface : public QWidget
{
    Q_OBJECT
public:
    explicit MpvSurface(QWidget *parent = nullptr);
    QPaintEngine *paintEngine() const override { return nullptr; }   // so o mpv desenha
};

// Separador PLAYER: reproducao nativa (libmpv) para testar HAP/DXV/NotchLC/ProRes...
class PlayerTab : public QWidget
{
    Q_OBJECT
public:
    explicit PlayerTab(Queue *queue, QWidget *parent = nullptr);
    ~PlayerTab() override;

    void openFile(const QString &path);
    bool isAvailable() const { return m_api != nullptr; }
    // Testes: grava o que o mpv esta a desenhar (so o video, nao o ecra) e o estado.
    void screenshotTo(const QString &png);
    QString statusText() const;
    QRect videoRectIn(QWidget *top) const;   // area do video em coordenadas de 'top'

protected:
    void showEvent(QShowEvent *e) override;

private:
    bool ensureMpv();                 // cria o mpv na 1.ª vez que o separador e mostrado
    void processEvents();             // eventos do mpv (thread principal)
    void command(const QList<QByteArray> &args);
    void setProp(const char *name, const QByteArray &value);
    QString propString(const char *name) const;
    void togglePause();
    void frameStep(int dir);
    void seekRelative(double s);
    void updateInfo();
    void updateTime();
    void refreshRecent();
    void setControlsEnabled(bool on);

    Queue *m_queue;
    const MpvApi *m_api = nullptr;
    QString m_unavailable;            // motivo se nao houver libmpv
    mpv_handle *m_mpv = nullptr;
    QString m_pendingFile;            // pedido antes de o mpv existir

    double m_pos = 0.0, m_dur = 0.0;
    bool m_paused = true;
    bool m_sliderHeld = false;
    qint64 m_drops = 0;

    QComboBox *m_recent = nullptr;
    QStackedLayout *m_stack = nullptr;
    MpvSurface *m_surface = nullptr;
    QLabel *m_message = nullptr;
    QSlider *m_seek = nullptr;
    QLabel *m_time = nullptr;
    QPushButton *m_playBtn = nullptr;
    QPushButton *m_loopBtn = nullptr;
    QPushButton *m_muteBtn = nullptr;
    QComboBox *m_speed = nullptr;
    QSlider *m_volume = nullptr;
    QLabel *m_info = nullptr;
    QWidget *m_controls = nullptr;
};
