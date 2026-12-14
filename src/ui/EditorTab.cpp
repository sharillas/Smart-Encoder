#include "EditorTab.h"

#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QShortcut>
#include <QVBoxLayout>

#include <cmath>

#include "Timeline.h"
#include "core/FrameGrabber.h"
#include "core/Queue.h"
#include "core/Settings.h"
#include "core/Tools.h"

namespace
{
const int kThumbs = 14;

QLabel *monoLabel(const QString &t)
{
    auto *l = new QLabel(t);
    l->setProperty("role", "label");
    return l;
}

QPushButton *toolBtn(const QString &text, const QString &tip)
{
    auto *b = new QPushButton(text);
    b->setToolTip(tip);
    b->setCursor(Qt::PointingHandCursor);
    b->setFocusPolicy(Qt::NoFocus);   // as teclas ficam para os atalhos do editor
    return b;
}
}

// ---------------------------------------------------------------- FrameView

FrameView::FrameView(QWidget *parent) : QWidget(parent)
{
    setMinimumHeight(220);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

void FrameView::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    p.setRenderHint(QPainter::Antialiasing, true);
    const QRectF r = rect().adjusted(0.5, 0.5, -0.5, -0.5);
    QPainterPath clip;
    clip.addRoundedRect(r, 10, 10);
    p.setClipPath(clip);
    p.fillRect(rect(), QColor("#080b11"));

    if (!m_img.isNull()) {
        const QSizeF s = QSizeF(m_img.size()).scaled(size(), Qt::KeepAspectRatio);
        const QRectF dst((width() - s.width()) / 2.0, (height() - s.height()) / 2.0,
                         s.width(), s.height());
        p.drawImage(dst, m_img);
    } else {
        p.setPen(QColor("#64748a"));
        p.drawText(rect(), Qt::AlignCenter,
                   m_msg.isEmpty() ? QStringLiteral("Sem imagem") : m_msg);
    }
    if (m_busy) {
        // Pequeno indicador no canto: a carregar o frame pedido.
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(56, 182, 245, 200));
        p.drawEllipse(QPointF(width() - 14, 14), 4, 4);
    }
    p.setClipping(false);
    p.setPen(QPen(QColor("#1c2533"), 1));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(r, 10, 10);
}

// ---------------------------------------------------------------- EditorTab

EditorTab::EditorTab(Queue *queue, QWidget *parent) : QWidget(parent), m_queue(queue)
{
    m_preview = new FrameGrabber(FrameGrabber::Mode::Latest, this);
    m_strip = new FrameGrabber(FrameGrabber::Mode::Fifo, this);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(16, 16, 16, 12);
    root->setSpacing(10);

    // --- ficheiro ---
    auto *top = new QHBoxLayout;
    top->setSpacing(10);
    top->addWidget(monoLabel(QStringLiteral("FICHEIRO")));
    m_fileCombo = new QComboBox;
    m_fileCombo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_fileCombo->setMinimumContentsLength(24);
    top->addWidget(m_fileCombo, 1);
    m_infoLabel = new QLabel;
    m_infoLabel->setProperty("role", "muted");
    top->addWidget(m_infoLabel);
    root->addLayout(top);

    // --- imagem + timeline ---
    m_view = new FrameView;
    root->addWidget(m_view, 1);
    m_timeline = new Timeline;
    root->addWidget(m_timeline);

    m_controls = new QWidget;
    auto *cv = new QVBoxLayout(m_controls);
    cv->setContentsMargins(0, 0, 0, 0);
    cv->setSpacing(8);

    // --- transporte ---
    auto *tr = new QHBoxLayout;
    tr->setSpacing(6);
    auto *bStart = toolBtn(QStringLiteral("«  INÍCIO"), QStringLiteral("Início  (Home)"));
    auto *bBack1s = toolBtn(QStringLiteral("−1 s"), QStringLiteral("Recuar 1 segundo  (Shift+←)"));
    auto *bBackF = toolBtn(QStringLiteral("−1 f"), QStringLiteral("Frame anterior  (←)"));
    m_timeLabel = new QLabel;
    m_timeLabel->setObjectName(QStringLiteral("timecode"));
    m_timeLabel->setAlignment(Qt::AlignCenter);
    m_timeLabel->setMinimumWidth(280);
    auto *bFwdF = toolBtn(QStringLiteral("+1 f"), QStringLiteral("Frame seguinte  (→)"));
    auto *bFwd1s = toolBtn(QStringLiteral("+1 s"), QStringLiteral("Avançar 1 segundo  (Shift+→)"));
    auto *bEnd = toolBtn(QStringLiteral("FIM  »"), QStringLiteral("Fim  (End)"));
    tr->addStretch(1);
    for (QWidget *w : {static_cast<QWidget *>(bStart), static_cast<QWidget *>(bBack1s),
                       static_cast<QWidget *>(bBackF)})
        tr->addWidget(w);
    tr->addWidget(m_timeLabel);
    for (QWidget *w : {static_cast<QWidget *>(bFwdF), static_cast<QWidget *>(bFwd1s),
                       static_cast<QWidget *>(bEnd)})
        tr->addWidget(w);
    tr->addStretch(1);
    cv->addLayout(tr);

    // --- edicao ---
    auto *ed = new QHBoxLayout;
    ed->setSpacing(6);
    auto *bIn = toolBtn(QStringLiteral("[  IN"), QStringLiteral("Início do vídeo final no frame atual  (I)"));
    auto *bOut = toolBtn(QStringLiteral("OUT  ]"), QStringLiteral("Fim do vídeo final no frame atual  (O)"));
    auto *bA = toolBtn(QStringLiteral("MARCA A"), QStringLiteral("Início do trecho a remover  (A)"));
    auto *bB = toolBtn(QStringLiteral("MARCA B"), QStringLiteral("Fim do trecho a remover  (B)"));
    m_cutBtn = toolBtn(QStringLiteral("CORTAR A→B"),
                       QStringLiteral("Remove o trecho entre A e B  (Delete)"));
    m_cutBtn->setProperty("primary", "true");
    m_undoBtn = toolBtn(QStringLiteral("DESFAZER"), QStringLiteral("Repõe o último trecho cortado  (Ctrl+Z)"));
    auto *bReset = toolBtn(QStringLiteral("REPOR"), QStringLiteral("Remove IN/OUT e todos os cortes"));
    bReset->setProperty("danger", "true");
    ed->addWidget(bIn);
    ed->addWidget(bOut);
    ed->addSpacing(8);
    ed->addWidget(bA);
    ed->addWidget(bB);
    ed->addWidget(m_cutBtn);
    ed->addSpacing(8);
    ed->addWidget(m_undoBtn);
    ed->addWidget(bReset);
    ed->addStretch(1);
    cv->addLayout(ed);

    m_summary = new QLabel;
    m_summary->setWordWrap(true);
    cv->addWidget(m_summary);
    auto *hint = new QLabel(QStringLiteral(
        "Teclas: ←/→ frame · Shift+←/→ 1 s · Home/End · I/O entrada/saída · A/B marca · "
        "Delete corta A→B · Ctrl+Z desfaz.  A edição fica guardada no item da fila "
        "e é aplicada ao vídeo e ao .wav na conversão."));
    hint->setProperty("role", "dim");
    hint->setWordWrap(true);
    cv->addWidget(hint);
    root->addWidget(m_controls);

    // --- ligacoes ---
    connect(m_fileCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) {
        if (!m_loadingCombo)
            loadCurrent();
    });
    connect(m_timeline, &Timeline::seekRequested, this, &EditorTab::seek);
    connect(bStart, &QPushButton::clicked, this, [this] { seek(0); });
    connect(bEnd, &QPushButton::clicked, this, [this] { seek(m_dur); });
    connect(bBack1s, &QPushButton::clicked, this, [this] { seek(m_pos - 1.0); });
    connect(bFwd1s, &QPushButton::clicked, this, [this] { seek(m_pos + 1.0); });
    connect(bBackF, &QPushButton::clicked, this, [this] { stepFrames(-1); });
    connect(bFwdF, &QPushButton::clicked, this, [this] { stepFrames(1); });
    connect(bIn, &QPushButton::clicked, this, &EditorTab::setIn);
    connect(bOut, &QPushButton::clicked, this, &EditorTab::setOut);
    connect(bA, &QPushButton::clicked, this, &EditorTab::markA);
    connect(bB, &QPushButton::clicked, this, &EditorTab::markB);
    connect(m_cutBtn, &QPushButton::clicked, this, &EditorTab::cutSelection);
    connect(m_undoBtn, &QPushButton::clicked, this, &EditorTab::undoCut);
    connect(bReset, &QPushButton::clicked, this, &EditorTab::resetEdit);

    auto sc = [this](const QKeySequence &k, auto fn) {
        auto *s = new QShortcut(k, this);
        s->setContext(Qt::WidgetWithChildrenShortcut);
        connect(s, &QShortcut::activated, this, fn);
    };
    sc(QKeySequence(Qt::Key_Left), [this] { stepFrames(-1); });
    sc(QKeySequence(Qt::Key_Right), [this] { stepFrames(1); });
    sc(QKeySequence(Qt::SHIFT | Qt::Key_Left), [this] { seek(m_pos - 1.0); });
    sc(QKeySequence(Qt::SHIFT | Qt::Key_Right), [this] { seek(m_pos + 1.0); });
    sc(QKeySequence(Qt::Key_Home), [this] { seek(0); });
    sc(QKeySequence(Qt::Key_End), [this] { seek(m_dur); });
    sc(QKeySequence(Qt::Key_I), [this] { setIn(); });
    sc(QKeySequence(Qt::Key_O), [this] { setOut(); });
    sc(QKeySequence(Qt::Key_A), [this] { markA(); });
    sc(QKeySequence(Qt::Key_B), [this] { markB(); });
    sc(QKeySequence(Qt::Key_Delete), [this] { cutSelection(); });
    sc(QKeySequence(Qt::CTRL | Qt::Key_Z), [this] { undoCut(); });

    connect(m_preview, &FrameGrabber::frameReady, this,
            [this](double, const QImage &img, int) {
                m_view->setBusy(false);
                if (!img.isNull())
                    m_view->setImage(img);
            });
    connect(m_strip, &FrameGrabber::frameReady, this,
            [this](double, const QImage &img, int tag) { m_timeline->setThumb(tag, img); });

    // A fila muda -> lista de ficheiros atualizada.
    connect(m_queue, &QAbstractItemModel::rowsInserted, this, &EditorTab::refreshFiles);
    connect(m_queue, &QAbstractItemModel::rowsRemoved, this, &EditorTab::refreshFiles);
    connect(m_queue, &QAbstractItemModel::modelReset, this, &EditorTab::refreshFiles);
    connect(m_queue, &Queue::runningChanged, this, [this](bool) { updateLabels(); });
    connect(m_queue, &Queue::editChanged, this, [this](int r) {
        if (r != m_row)
            return;
        m_edit = m_queue->jobAt(r).edit;   // edicao alterada por fora (ex.: --edit)
        m_timeline->setEdit(m_edit);
        if (m_pos <= 1e-6 && m_edit.in > 0)
            seek(m_edit.in);               // ainda no inicio: mostra o ponto de entrada
        updateLabels();
    });

    setFocusPolicy(Qt::StrongFocus);
    refreshFiles();
}

double EditorTab::fps() const { return m_fps > 0 ? m_fps : 25.0; }

double EditorTab::frameTime(double t) const
{
    // Pontos de edicao e navegacao sempre no inicio de um frame.
    const double f = fps();
    double n = std::floor(t * f + 1e-6);
    const double last = std::max(0.0, std::floor(m_dur * f - 1e-6));
    return std::clamp(n, 0.0, last) / f;
}

void EditorTab::refreshFiles()
{
    const int keepRow = m_row;
    m_loadingCombo = true;
    m_fileCombo->clear();
    int sel = -1;
    for (int r = 0; r < m_queue->count(); ++r) {
        const Job &j = m_queue->jobAt(r);
        if (j.isImage || j.info.duration <= 0)
            continue;
        m_fileCombo->addItem(m_queue->itemName(r), r);
        if (r == keepRow)
            sel = m_fileCombo->count() - 1;
    }
    m_loadingCombo = false;
    if (m_fileCombo->count() == 0) {
        m_row = -1;
        loadCurrent();
        return;
    }
    if (sel < 0)
        sel = 0;
    if (m_fileCombo->currentIndex() != sel)
        m_fileCombo->setCurrentIndex(sel);   // dispara loadCurrent
    else if (m_fileCombo->itemData(sel).toInt() != m_row)
        loadCurrent();
}

void EditorTab::openRow(int row)
{
    const int i = m_fileCombo->findData(row);
    if (i < 0)
        return;
    if (m_fileCombo->currentIndex() == i)
        loadCurrent();
    else
        m_fileCombo->setCurrentIndex(i);
}

void EditorTab::loadCurrent()
{
    m_preview->clear();
    m_strip->clear();
    m_timeline->clearThumbs();
    m_markA = m_markB = -1.0;
    m_thumbsFor = false;

    const QVariant d = m_fileCombo->currentData();
    m_row = d.isValid() ? d.toInt() : -1;
    if (m_row < 0 || m_row >= m_queue->count()) {
        m_row = -1;
        m_dur = 0;
        m_edit.clear();
        m_view->setImage({});
        m_view->setMessage(QStringLiteral("Adiciona vídeos no separador CONVERTER para os editar aqui."));
        m_timeline->setDuration(0);
        m_timeline->setEdit(m_edit);
        m_infoLabel->clear();
        m_controls->setEnabled(false);
        updateLabels();
        return;
    }

    const Job &j = m_queue->jobAt(m_row);
    m_dur = j.info.duration;
    m_fps = j.isSequence ? Settings::instance().importFps().toDouble() : j.info.fps;
    if (m_fps <= 0)
        m_fps = 25.0;
    m_edit = j.edit;
    m_infoLabel->setText(QStringLiteral("%1×%2  ·  %3 fps  ·  %4")
                             .arg(j.info.width).arg(j.info.height)
                             .arg(m_fps, 0, 'f', m_fps == std::floor(m_fps) ? 0 : 3)
                             .arg(fmtTime(m_dur)));

    const Settings &cfg = Settings::instance();
    const QString ff = Tools::resolve("ffmpeg", cfg.ffmpegPath());
    QStringList in;
    if (j.isSequence)
        in = {"-framerate", cfg.importFps(), "-start_number", QString::number(j.seqStart),
              "-i", j.seqPattern};
    else
        in = {"-i", j.input};
    m_preview->setSource(ff, in);
    m_strip->setSource(ff, in);

    m_view->setImage({});
    m_view->setMessage(ff.isEmpty() ? QStringLiteral("FFmpeg não encontrado.")
                                    : QStringLiteral("A carregar…"));
    m_timeline->setDuration(m_dur);
    m_timeline->setEdit(m_edit);
    m_timeline->setMarks(-1, -1);
    m_controls->setEnabled(true);

    m_pos = -1;
    seek(m_edit.in > 0 ? m_edit.in : 0.0);
    if (isVisible())
        requestThumbs();
}

void EditorTab::requestThumbs()
{
    if (m_thumbsFor || m_row < 0 || m_dur <= 0)
        return;
    m_thumbsFor = true;
    m_timeline->setThumbCount(kThumbs);
    for (int i = 0; i < kThumbs; ++i)
        m_strip->request(frameTime((i + 0.5) * m_dur / kThumbs), 90, i);
}

void EditorTab::showEvent(QShowEvent *e)
{
    QWidget::showEvent(e);
    requestThumbs();   // so gasta ffmpeg quando o separador e mostrado
    setFocus();
}

void EditorTab::resizeEvent(QResizeEvent *e)
{
    QWidget::resizeEvent(e);
}

void EditorTab::seek(double t)
{
    if (m_row < 0 || m_dur <= 0)
        return;
    const double nt = frameTime(t);
    if (std::abs(nt - m_pos) < 1e-9)
        return;
    m_pos = nt;
    m_timeline->setPosition(m_pos);
    updateLabels();
    // Um pouco antes do inicio do frame: o -ss exato devolve o 1.º frame com pts >= ss.
    const int h = std::clamp(int(m_view->height() * m_view->devicePixelRatioF()), 360, 1080);
    m_view->setBusy(true);
    m_preview->request(std::max(0.0, m_pos - 0.25 / fps()), h);
}

void EditorTab::stepFrames(int n)
{
    seek(m_pos + n / fps() + 1e-6);
}

void EditorTab::setIn()
{
    if (m_row < 0)
        return;
    const double outT = m_edit.out < 0 ? m_dur : m_edit.out;
    if (m_pos >= outT - 0.5 / fps())
        return;   // IN tem de ficar antes do OUT
    m_edit.in = m_pos;
    commit();
}

void EditorTab::setOut()
{
    if (m_row < 0)
        return;
    // OUT exclusivo: o frame atual e o ultimo a ficar.
    const double t = std::min(m_dur, m_pos + 1.0 / fps());
    if (t <= m_edit.in + 0.5 / fps())
        return;
    m_edit.out = (t >= m_dur - 1e-6) ? -1.0 : t;
    commit();
}

void EditorTab::markA()
{
    m_markA = m_pos;
    if (m_markB >= 0 && m_markB <= m_markA)
        m_markB = -1;
    m_timeline->setMarks(m_markA, m_markB);
    updateLabels();
}

void EditorTab::markB()
{
    // B inclusivo: o frame atual tambem e removido.
    const double t = std::min(m_dur, m_pos + 1.0 / fps());
    if (m_markA < 0 || t <= m_markA) {
        m_markA = m_pos;   // sem A valido: comeca a selecao aqui
        m_markB = -1;
    } else {
        m_markB = t;
    }
    m_timeline->setMarks(m_markA, m_markB);
    updateLabels();
}

void EditorTab::cutSelection()
{
    if (m_row < 0 || m_markA < 0 || m_markB <= m_markA)
        return;
    const Segment cut{m_markA, m_markB};
    EditList next = m_edit;
    next.cuts.append(cut);
    if (next.keep(m_dur).isEmpty()) {
        m_summary->setText(QStringLiteral("<span style='color:#f87171'>Esse corte não deixava "
                                          "nada para converter.</span>"));
        return;
    }
    m_edit = next;
    m_markA = m_markB = -1;
    m_timeline->setMarks(-1, -1);
    commit();
    seek(cut.a);   // fica no ponto de juncao
}

void EditorTab::undoCut()
{
    if (m_row < 0 || m_edit.cuts.isEmpty())
        return;
    m_edit.cuts.removeLast();
    commit();
}

void EditorTab::resetEdit()
{
    if (m_row < 0)
        return;
    m_edit.clear();
    m_markA = m_markB = -1;
    m_timeline->setMarks(-1, -1);
    commit();
}

void EditorTab::commit()
{
    m_queue->setEdit(m_row, m_edit);
    m_timeline->setEdit(m_edit);
    // Atualiza o nome no seletor (o "✂" e mostrado na fila).
    updateLabels();
}

void EditorTab::updateLabels()
{
    if (m_row < 0 || m_dur <= 0) {
        m_timeLabel->setText(QStringLiteral("--:--.---  /  --:--.---"));
        m_summary->clear();
        return;
    }
    const qint64 frame = qint64(std::llround(m_pos * fps()));
    m_timeLabel->setText(QStringLiteral("%1  /  %2   ·   frame %3")
                             .arg(fmtTime(m_pos), fmtTime(m_dur)).arg(frame));

    const bool editable = m_queue->isEditable(m_row);
    m_controls->setEnabled(editable);
    m_cutBtn->setEnabled(m_markA >= 0 && m_markB > m_markA);
    m_undoBtn->setEnabled(!m_edit.cuts.isEmpty());

    QString s;
    if (!editable) {
        s = QStringLiteral("<span style='color:#fbbf24'>Este item está a ser convertido — "
                           "a edição fica bloqueada até terminar.</span>");
    } else if (!m_edit.isActive(m_dur)) {
        s = QStringLiteral("<span style='color:#9aabc0'>Sem cortes: converte o ficheiro inteiro "
                           "(%1).</span>").arg(fmtTime(m_dur));
    } else {
        const QVector<Segment> k = m_edit.keep(m_dur);
        QStringList parts;
        for (const Segment &g : k)
            parts << QStringLiteral("%1–%2").arg(fmtTime(g.a), fmtTime(g.b));
        s = QStringLiteral("<span style='color:#34d399'>Resultado: %1 de %2</span>"
                           "<span style='color:#9aabc0'>  ·  %3 trecho(s): %4</span>")
                .arg(fmtTime(m_edit.keptDuration(m_dur)), fmtTime(m_dur))
                .arg(k.size())
                .arg(parts.join(QStringLiteral(", ")));
    }
    if (m_markA >= 0)
        s += QStringLiteral("<br><span style='color:#38b6f5'>Seleção: A %1%2</span>")
                 .arg(fmtTime(m_markA),
                      m_markB > m_markA ? QStringLiteral("  →  B %1  (%2)")
                                              .arg(fmtTime(m_markB), fmtTime(m_markB - m_markA))
                                        : QStringLiteral("  →  marca B (tecla B)"));
    m_summary->setText(s);
}
