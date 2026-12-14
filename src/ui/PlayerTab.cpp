#include "PlayerTab.h"

#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QShortcut>
#include <QSlider>
#include <QStackedLayout>
#include <QVBoxLayout>

#include <cmath>
#include <functional>

#include "core/EditList.h"
#include "core/Queue.h"
#include "core/Settings.h"
#include "player/MpvApi.h"

namespace
{
enum Obs : uint64_t {
    ObsTime = 1, ObsDuration, ObsPause, ObsDrops, ObsVolume, ObsMute, ObsLoop,
    ObsVideoParams, ObsHwdec, ObsCodec,
};

QPushButton *ctlBtn(const QString &t, const QString &tip, bool checkable = false)
{
    auto *b = new QPushButton(t);
    b->setToolTip(tip);
    b->setCursor(Qt::PointingHandCursor);
    b->setFocusPolicy(Qt::NoFocus);
    b->setCheckable(checkable);
    return b;
}

void wakeup(void *ctx)
{
    // Chamado numa thread do mpv: passa para a thread principal.
    QMetaObject::invokeMethod(static_cast<QObject *>(ctx), "mpvWake", Qt::QueuedConnection);
}
}

// Encaminha o "acordar" do mpv para PlayerTab::processEvents (slot por nome).
class MpvWaker : public QObject
{
    Q_OBJECT
public:
    explicit MpvWaker(std::function<void()> fn, QObject *parent) : QObject(parent), m_fn(std::move(fn)) {}
    Q_INVOKABLE void mpvWake() { m_fn(); }

private:
    std::function<void()> m_fn;
};

// ---------------------------------------------------------------- MpvSurface

MpvSurface::MpvSurface(QWidget *parent) : QWidget(parent)
{
    setAttribute(Qt::WA_NativeWindow);
    setAttribute(Qt::WA_DontCreateNativeAncestors);
    setAttribute(Qt::WA_NoSystemBackground);
    setAttribute(Qt::WA_PaintOnScreen);
    setMinimumHeight(220);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

// ---------------------------------------------------------------- PlayerTab

PlayerTab::PlayerTab(Queue *queue, QWidget *parent) : QWidget(parent), m_queue(queue)
{
    m_api = MpvApi::get(&m_unavailable);
    // Sem janelas reais (render offscreen das capturas de design) nao ha onde desenhar.
    if (m_api && QGuiApplication::platformName() == QLatin1String("offscreen")) {
        m_api = nullptr;
        m_unavailable = QStringLiteral("Pré-visualização sem janela: o vídeo aparece na app real.");
    }

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(16, 16, 16, 12);
    root->setSpacing(10);

    // --- ficheiro ---
    auto *top = new QHBoxLayout;
    top->setSpacing(10);
    auto *lbl = new QLabel(QStringLiteral("FICHEIRO"));
    lbl->setProperty("role", "label");
    top->addWidget(lbl);
    m_recent = new QComboBox;
    m_recent->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_recent->setMinimumContentsLength(24);
    m_recent->setPlaceholderText(QStringLiteral("Abre um ficheiro ou converte algo na fila"));
    top->addWidget(m_recent, 1);
    auto *openBtn = ctlBtn(QStringLiteral("ABRIR…"), QStringLiteral("Abrir um vídeo no player"));
    top->addWidget(openBtn);
    root->addLayout(top);

    // --- video (ou mensagem) ---
    auto *videoBox = new QFrame;
    videoBox->setObjectName(QStringLiteral("videoBox"));
    m_stack = new QStackedLayout(videoBox);
    m_stack->setContentsMargins(1, 1, 1, 1);
    m_surface = new MpvSurface;
    m_message = new QLabel;
    m_message->setAlignment(Qt::AlignCenter);
    m_message->setWordWrap(true);
    m_message->setProperty("role", "dim");
    m_stack->addWidget(m_message);
    m_stack->addWidget(m_surface);
    root->addWidget(videoBox, 1);

    m_controls = new QWidget;
    auto *cv = new QVBoxLayout(m_controls);
    cv->setContentsMargins(0, 0, 0, 0);
    cv->setSpacing(8);

    m_seek = new QSlider(Qt::Horizontal);
    m_seek->setObjectName(QStringLiteral("seekSlider"));
    m_seek->setRange(0, 10000);
    m_seek->setFocusPolicy(Qt::NoFocus);
    cv->addWidget(m_seek);

    auto *row = new QHBoxLayout;
    row->setSpacing(6);
    auto *bBack = ctlBtn(QStringLiteral("−1 f"), QStringLiteral("Frame anterior  (←)"));
    m_playBtn = ctlBtn(QStringLiteral("REPRODUZIR"), QStringLiteral("Reproduzir / pausa  (Espaço)"));
    m_playBtn->setProperty("primary", "true");
    m_playBtn->setMinimumWidth(130);
    auto *bFwd = ctlBtn(QStringLiteral("+1 f"), QStringLiteral("Frame seguinte  (→)"));
    m_time = new QLabel(QStringLiteral("--:--.---  /  --:--.---"));
    m_time->setObjectName(QStringLiteral("timecode"));
    m_time->setMinimumWidth(m_time->fontMetrics().horizontalAdvance(QStringLiteral("00:00:00.000  /  00:00:00.000")) + 40);
    m_time->setAlignment(Qt::AlignCenter);
    m_loopBtn = ctlBtn(QStringLiteral("LOOP"), QStringLiteral("Repetir o ficheiro  (L)"), true);
    m_loopBtn->setChecked(true);
    m_speed = new QComboBox;
    for (const char *s : {"0.25", "0.5", "1", "1.5", "2"})
        m_speed->addItem(QStringLiteral("%1×").arg(QString::fromLatin1(s)), QString::fromLatin1(s));
    m_speed->setCurrentIndex(2);
    m_speed->setToolTip(QStringLiteral("Velocidade"));
    m_speed->setFocusPolicy(Qt::NoFocus);
    m_muteBtn = ctlBtn(QStringLiteral("SOM"), QStringLiteral("Silenciar  (M)"), true);
    m_volume = new QSlider(Qt::Horizontal);
    m_volume->setObjectName(QStringLiteral("volumeSlider"));
    m_volume->setRange(0, 100);
    m_volume->setValue(80);
    m_volume->setFixedWidth(110);
    m_volume->setFocusPolicy(Qt::NoFocus);
    row->addWidget(bBack);
    row->addWidget(m_playBtn);
    row->addWidget(bFwd);
    row->addSpacing(8);
    row->addWidget(m_time);
    row->addStretch(1);
    row->addWidget(m_loopBtn);
    row->addWidget(m_speed);
    row->addSpacing(8);
    row->addWidget(m_muteBtn);
    row->addWidget(m_volume);
    cv->addLayout(row);

    m_info = new QLabel;
    m_info->setProperty("role", "muted");
    m_info->setTextFormat(Qt::RichText);
    cv->addWidget(m_info);
    auto *hint = new QLabel(QStringLiteral(
        "Teclas: Espaço reproduz/pausa · ←/→ frame · Shift+←/→ 5 s · Home início · L loop · M som.  "
        "Motor: libmpv (FFmpeg) com descodificação por GPU quando disponível."));
    hint->setProperty("role", "dim");
    hint->setWordWrap(true);
    cv->addWidget(hint);
    root->addWidget(m_controls);

    // --- ligacoes ---
    connect(openBtn, &QPushButton::clicked, this, [this] {
        const QString f = QFileDialog::getOpenFileName(
            this, QStringLiteral("Abrir vídeo"), Settings::instance().lastInputDir(),
            QStringLiteral("Vídeo (*.mov *.mp4 *.mkv *.avi *.mxf *.webm *.m4v);;Todos (*.*)"));
        if (!f.isEmpty())
            openFile(f);
    });
    connect(m_recent, QOverload<int>::of(&QComboBox::activated), this, [this](int i) {
        const QString p = m_recent->itemData(i).toString();
        if (!p.isEmpty())
            openFile(p);
    });
    connect(m_playBtn, &QPushButton::clicked, this, &PlayerTab::togglePause);
    connect(bBack, &QPushButton::clicked, this, [this] { frameStep(-1); });
    connect(bFwd, &QPushButton::clicked, this, [this] { frameStep(1); });
    connect(m_loopBtn, &QPushButton::toggled, this,
            [this](bool on) { setProp("loop-file", on ? "inf" : "no"); });
    connect(m_speed, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) { setProp("speed", m_speed->currentData().toString().toUtf8()); });
    connect(m_muteBtn, &QPushButton::toggled, this, [this](bool on) {
        setProp("mute", on ? "yes" : "no");
        m_muteBtn->setText(on ? QStringLiteral("MUDO") : QStringLiteral("SOM"));
    });
    connect(m_volume, &QSlider::valueChanged, this,
            [this](int v) { setProp("volume", QByteArray::number(v)); });
    connect(m_seek, &QSlider::sliderPressed, this, [this] { m_sliderHeld = true; });
    connect(m_seek, &QSlider::sliderMoved, this, [this](int v) {
        if (m_dur > 0)   // rapido (keyframes) enquanto arrasta
            command({"seek", QByteArray::number(v / 10000.0 * m_dur, 'f', 3), "absolute+keyframes"});
    });
    connect(m_seek, &QSlider::sliderReleased, this, [this] {
        m_sliderHeld = false;
        if (m_dur > 0)   // exato ao largar
            command({"seek", QByteArray::number(m_seek->value() / 10000.0 * m_dur, 'f', 3),
                     "absolute+exact"});
    });

    auto sc = [this](const QKeySequence &k, auto fn) {
        auto *s = new QShortcut(k, this);
        s->setContext(Qt::WidgetWithChildrenShortcut);
        connect(s, &QShortcut::activated, this, fn);
    };
    sc(QKeySequence(Qt::Key_Space), [this] { togglePause(); });
    sc(QKeySequence(Qt::Key_Left), [this] { frameStep(-1); });
    sc(QKeySequence(Qt::Key_Right), [this] { frameStep(1); });
    sc(QKeySequence(Qt::SHIFT | Qt::Key_Left), [this] { seekRelative(-5); });
    sc(QKeySequence(Qt::SHIFT | Qt::Key_Right), [this] { seekRelative(5); });
    sc(QKeySequence(Qt::Key_Home), [this] { command({"seek", "0", "absolute+exact"}); });
    sc(QKeySequence(Qt::Key_L), [this] { m_loopBtn->toggle(); });
    sc(QKeySequence(Qt::Key_M), [this] { m_muteBtn->toggle(); });

    connect(m_queue, &QAbstractItemModel::rowsInserted, this, &PlayerTab::refreshRecent);
    connect(m_queue, &QAbstractItemModel::rowsRemoved, this, &PlayerTab::refreshRecent);
    connect(m_queue, &QAbstractItemModel::modelReset, this, &PlayerTab::refreshRecent);
    connect(m_queue, &Queue::queueFinished, this, [this](int, int) { refreshRecent(); });

    setFocusPolicy(Qt::StrongFocus);
    if (!m_api) {
        m_message->setText(QStringLiteral("Player indisponível.\n%1").arg(m_unavailable));
        m_stack->setCurrentWidget(m_message);
    } else {
        m_message->setText(QStringLiteral("Abre um vídeo (ABRIR…, a lista acima, ou arrasta-o para aqui)."));
        m_stack->setCurrentWidget(m_message);
    }
    setControlsEnabled(false);
    refreshRecent();
}

PlayerTab::~PlayerTab()
{
    if (m_mpv && m_api) {
        m_api->set_wakeup_callback(m_mpv, nullptr, nullptr);
        m_api->terminate_destroy(m_mpv);
        m_mpv = nullptr;
    }
}

void PlayerTab::showEvent(QShowEvent *e)
{
    QWidget::showEvent(e);
    setFocus();
    if (m_api && !m_pendingFile.isEmpty()) {
        const QString f = m_pendingFile;
        m_pendingFile.clear();
        openFile(f);
    }
}

bool PlayerTab::ensureMpv()
{
    if (m_mpv)
        return true;
    if (!m_api)
        return false;
    m_mpv = m_api->create();
    if (!m_mpv)
        return false;

    m_stack->setCurrentWidget(m_surface);   // a janela nativa tem de existir antes do "wid"
    const QByteArray wid = QByteArray::number(qint64(m_surface->winId()));
    auto opt = [this](const char *k, const char *v) { m_api->set_option_string(m_mpv, k, v); };
    opt("wid", wid.constData());
    opt("config", "no");                    // nao le mpv.conf do utilizador
    opt("load-scripts", "no");
    opt("ytdl", "no");
    opt("terminal", "no");
    opt("osc", "no");
    opt("input-default-bindings", "no");    // as teclas sao do Smart Encoder
    opt("input-vo-keyboard", "no");
    opt("input-cursor", "no");
    opt("cursor-autohide", "no");
    opt("hwdec", "auto-safe");              // GPU quando seguro (HAP/NotchLC: CPU)
    opt("keep-open", "always");             // no fim fica no ultimo frame
    opt("idle", "yes");
    opt("hr-seek", "yes");                  // saltos exatos ao frame
    opt("loop-file", "inf");
    opt("volume", "80");
    opt("osd-level", "1");
    opt("background-color", "#080b11");
    if (m_api->initialize(m_mpv) < 0) {
        m_api->terminate_destroy(m_mpv);
        m_mpv = nullptr;
        m_message->setText(QStringLiteral("Falha a iniciar o libmpv."));
        m_stack->setCurrentWidget(m_message);
        return false;
    }
    m_api->observe_property(m_mpv, ObsTime, "time-pos", MPV_FORMAT_DOUBLE);
    m_api->observe_property(m_mpv, ObsDuration, "duration", MPV_FORMAT_DOUBLE);
    m_api->observe_property(m_mpv, ObsPause, "pause", MPV_FORMAT_FLAG);
    m_api->observe_property(m_mpv, ObsDrops, "frame-drop-count", MPV_FORMAT_INT64);
    m_api->observe_property(m_mpv, ObsVideoParams, "video-params", MPV_FORMAT_NONE);
    m_api->observe_property(m_mpv, ObsHwdec, "hwdec-current", MPV_FORMAT_NONE);
    m_api->observe_property(m_mpv, ObsCodec, "video-codec", MPV_FORMAT_NONE);

    auto *waker = new MpvWaker([this] { processEvents(); }, this);
    m_api->set_wakeup_callback(m_mpv, wakeup, waker);
    return true;
}

void PlayerTab::openFile(const QString &path)
{
    if (!m_api) {
        m_message->setText(QStringLiteral("Player indisponível.\n%1").arg(m_unavailable));
        return;
    }
    if (!isVisible()) {      // cria o mpv so com o separador visivel (janela nativa pronta)
        m_pendingFile = path;
        return;
    }
    if (!ensureMpv())
        return;
    Settings::instance().setLastInputDir(QFileInfo(path).absolutePath());
    m_stack->setCurrentWidget(m_surface);
    m_drops = 0;
    command({"loadfile", path.toUtf8(), "replace"});
    setProp("pause", "no");

    // Mostra o ficheiro escolhido na lista (acrescenta se nao existir).
    int i = m_recent->findData(path);
    if (i < 0) {
        m_recent->addItem(QFileInfo(path).fileName(), path);
        i = m_recent->count() - 1;
        m_recent->setItemData(i, true, Qt::UserRole + 1);   // aberto a mao: fica na lista
    }
    m_recent->setCurrentIndex(i);
    setControlsEnabled(true);
    setFocus();
}

void PlayerTab::command(const QList<QByteArray> &args)
{
    if (!m_mpv)
        return;
    QVector<const char *> argv;
    for (const QByteArray &a : args)
        argv << a.constData();
    argv << nullptr;
    m_api->command(m_mpv, argv.data());
}

void PlayerTab::setProp(const char *name, const QByteArray &value)
{
    if (m_mpv)
        m_api->set_property_string(m_mpv, name, value.constData());
}

QString PlayerTab::propString(const char *name) const
{
    if (!m_mpv)
        return {};
    char *s = m_api->get_property_string(m_mpv, name);
    if (!s)
        return {};
    const QString r = QString::fromUtf8(s);
    m_api->free(s);
    return r;
}

void PlayerTab::screenshotTo(const QString &png)
{
    command({"screenshot-to-file", png.toUtf8(), "window"});
}

QRect PlayerTab::videoRectIn(QWidget *top) const
{
    return QRect(m_surface->mapTo(top, QPoint(0, 0)), m_surface->size());
}

QString PlayerTab::statusText() const
{
    if (!m_api)
        return QStringLiteral("indisponivel: ") + m_unavailable;
    return QStringLiteral("mpv=%8 visivel=%9 pendente='%10' msg='%11' | "
                          "pos=%1 dur=%2 paused=%3 drops=%4 vo=%5 hwdec=%6 | %7")
        .arg(m_pos, 0, 'f', 3).arg(m_dur, 0, 'f', 3).arg(m_paused).arg(m_drops)
        .arg(propString("current-vo"), propString("hwdec-current"), m_info->text())
        .arg(m_mpv != nullptr).arg(isVisible()).arg(m_pendingFile, m_message->text());
}

void PlayerTab::togglePause()
{
    if (m_mpv)
        command({"cycle", "pause"});
}

void PlayerTab::frameStep(int dir)
{
    if (m_mpv)
        command({dir < 0 ? QByteArray("frame-back-step") : QByteArray("frame-step")});
}

void PlayerTab::seekRelative(double s)
{
    if (m_mpv)
        command({"seek", QByteArray::number(s, 'f', 3), "relative+exact"});
}

void PlayerTab::processEvents()
{
    if (!m_mpv)
        return;
    bool info = false;
    for (;;) {
        mpv_event *ev = m_api->wait_event(m_mpv, 0);
        if (ev->event_id == MPV_EVENT_NONE)
            break;
        switch (ev->event_id) {
        case MPV_EVENT_PROPERTY_CHANGE: {
            auto *p = static_cast<mpv_event_property *>(ev->data);
            switch (ev->reply_userdata) {
            case ObsTime:
                m_pos = (p->format == MPV_FORMAT_DOUBLE) ? *static_cast<double *>(p->data) : 0.0;
                updateTime();
                break;
            case ObsDuration:
                m_dur = (p->format == MPV_FORMAT_DOUBLE) ? *static_cast<double *>(p->data) : 0.0;
                updateTime();
                break;
            case ObsPause:
                m_paused = (p->format == MPV_FORMAT_FLAG) && *static_cast<int *>(p->data);
                m_playBtn->setText(m_paused ? QStringLiteral("REPRODUZIR") : QStringLiteral("PAUSA"));
                break;
            case ObsDrops:
                m_drops = (p->format == MPV_FORMAT_INT64) ? *static_cast<int64_t *>(p->data) : 0;
                info = true;
                break;
            default:
                info = true;
            }
            break;
        }
        case MPV_EVENT_FILE_LOADED:
            info = true;
            break;
        case MPV_EVENT_END_FILE: {
            auto *ef = static_cast<mpv_event_end_file *>(ev->data);
            if (ef && ef->reason == MPV_END_FILE_REASON_ERROR) {
                m_info->setText(QStringLiteral("<span style='color:#f87171'>Não foi possível "
                                               "reproduzir: %1</span>")
                                    .arg(QString::fromUtf8(m_api->error_string(ef->error))));
            }
            break;
        }
        case MPV_EVENT_SHUTDOWN:
            m_api->set_wakeup_callback(m_mpv, nullptr, nullptr);
            m_api->terminate_destroy(m_mpv);
            m_mpv = nullptr;
            setControlsEnabled(false);
            return;
        default:
            break;
        }
    }
    if (info)
        updateInfo();
}

void PlayerTab::updateTime()
{
    m_time->setText(QStringLiteral("%1  /  %2").arg(fmtTime(m_pos), fmtTime(m_dur)));
    if (!m_sliderHeld && m_dur > 0) {
        const QSignalBlocker b(m_seek);
        m_seek->setValue(int(std::lround(m_pos / m_dur * 10000.0)));
    }
}

void PlayerTab::updateInfo()
{
    const QString codec = propString("video-codec");
    if (codec.isEmpty()) {
        m_info->clear();
        return;
    }
    const QString w = propString("video-params/w"), h = propString("video-params/h");
    const QString pix = propString("video-params/pixelformat");
    const double fps = propString("container-fps").toDouble();
    QString hw = propString("hwdec-current");
    const bool gpu = !hw.isEmpty() && hw != QLatin1String("no");
    hw = gpu ? QStringLiteral("GPU (%1)").arg(hw) : QStringLiteral("CPU");
    const QString audio = propString("audio-codec-name");
    m_info->setText(QStringLiteral(
                        "<span style='color:#e6edf5'>%1</span>  ·  %2×%3  ·  %4 fps  ·  %5"
                        "  ·  descodificação: %6  ·  áudio: %7  ·  "
                        "<span style='color:%8'>frames perdidos: %9</span>")
                        .arg(codec.toHtmlEscaped(), w, h)
                        .arg(fps > 0 ? QString::number(fps, 'f', fps == std::floor(fps) ? 0 : 3)
                                     : QStringLiteral("?"))
                        .arg(pix.isEmpty() ? QStringLiteral("?") : pix, hw,
                             audio.isEmpty() ? QStringLiteral("sem") : audio,
                             m_drops > 0 ? QStringLiteral("#fbbf24") : QStringLiteral("#34d399"))
                        .arg(m_drops));
}

void PlayerTab::refreshRecent()
{
    // Entradas e saidas ja convertidas da fila + o que foi aberto a mao.
    const QString cur = m_recent->currentData().toString();
    QStringList manual;
    for (int i = 0; i < m_recent->count(); ++i)
        if (m_recent->itemData(i, Qt::UserRole + 1).toBool())
            manual << m_recent->itemData(i).toString();
    if (!cur.isEmpty() && !manual.contains(cur))
        manual << cur;

    const QSignalBlocker b(m_recent);
    m_recent->clear();
    QStringList seen;
    auto add = [&](const QString &path, const QString &label, bool man) {
        if (path.isEmpty() || seen.contains(path) || !QFileInfo::exists(path))
            return;
        seen << path;
        m_recent->addItem(label, path);
        m_recent->setItemData(m_recent->count() - 1, man, Qt::UserRole + 1);
    };
    for (int r = 0; r < m_queue->count(); ++r) {
        const Job &j = m_queue->jobAt(r);
        if (j.isImage || j.isSequence)
            continue;
        if (j.state == JobState::Done && QFileInfo(j.movOut).isFile())
            add(j.movOut, QStringLiteral("▸ %1   (convertido)").arg(QFileInfo(j.movOut).fileName()), false);
        add(j.input, QFileInfo(j.input).fileName(), false);
    }
    for (const QString &m : manual)
        add(m, QFileInfo(m).fileName(), true);
    const int i = m_recent->findData(cur);
    m_recent->setCurrentIndex(i);
}

void PlayerTab::setControlsEnabled(bool on)
{
    m_controls->setEnabled(on);
}

#include "PlayerTab.moc"
