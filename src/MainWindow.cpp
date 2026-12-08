#include "MainWindow.h"

#include <QComboBox>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QPixmap>
#include <QMimeData>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QShowEvent>
#include <QSplitter>
#include <QStatusBar>
#include <QStyle>
#include <QTableView>
#include <QUrl>
#include <QVBoxLayout>

#include "WinDark.h"
#include "core/Codecs.h"
#include "core/Queue.h"
#include "core/Settings.h"
#include "core/Tools.h"
#include "ui/ProgressDelegate.h"

namespace {
QLabel *sectionLabel(const QString &text)
{
    auto *l = new QLabel(text);
    l->setProperty("role", "label");
    return l;
}
void setProp(QWidget *w, const char *name, const char *value)
{
    w->setProperty(name, value);
}
}

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    setWindowTitle(QStringLiteral("Smart Encoder"));
    setWindowIcon(QIcon(QStringLiteral(":/app.ico")));
    resize(1180, 760);
    setMinimumSize(1000, 660);
    setAcceptDrops(true);

    m_queue = new Queue(this);

    auto *central = new QWidget(this);
    auto *root = new QVBoxLayout(central);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    root->addWidget(buildHeader());

    auto *bodyWrap = new QWidget;
    auto *bodyLay = new QVBoxLayout(bodyWrap);
    bodyLay->setContentsMargins(16, 16, 16, 12);
    bodyLay->setSpacing(12);

    auto *split = new QSplitter(Qt::Horizontal);
    split->addWidget(buildQueuePanel());
    split->addWidget(buildSettingsPanel());
    split->setStretchFactor(0, 1);
    split->setStretchFactor(1, 0);
    split->setSizes({760, 380});
    bodyLay->addWidget(split, 1);

    bodyLay->addWidget(buildActionsBar());
    bodyLay->addWidget(buildLogPanel());

    root->addWidget(bodyWrap, 1);
    setCentralWidget(central);
    statusBar()->showMessage(QStringLiteral("Pronto."));

    loadSettings();
    refreshFfmpegStatus();
    refreshCount();

    // Sinais da fila.
    connect(m_queue, &Queue::logLine, this, [this](const QString &l) {
        m_log->appendPlainText(l);
    });
    connect(m_queue, &Queue::runningChanged, this, &MainWindow::setRunning);
    connect(m_queue, &Queue::overallProgress, this, [this](int done, int total) {
        m_overall->setMaximum(qMax(total, 1));
        m_overall->setValue(done);
        statusBar()->showMessage(QStringLiteral("A processar %1/%2").arg(done).arg(total));
    });
    connect(m_queue, &Queue::queueFinished, this, [this](int ok, int total) {
        m_overall->setValue(m_overall->maximum());
        statusBar()->showMessage(QStringLiteral("Concluido: %1/%2 com sucesso.").arg(ok).arg(total));
        m_log->appendPlainText(QStringLiteral("== Concluido: %1/%2 ==").arg(ok).arg(total));
    });
    connect(m_queue, &QAbstractItemModel::rowsInserted, this, &MainWindow::refreshCount);
    connect(m_queue, &QAbstractItemModel::rowsRemoved, this, &MainWindow::refreshCount);
    connect(m_queue, &QAbstractItemModel::modelReset, this, &MainWindow::refreshCount);
}

void MainWindow::showEvent(QShowEvent *e)
{
    QMainWindow::showEvent(e);
    static bool once = false;
    if (!once) {
        once = true;
        enableDarkTitleBar(winId());
    }
}

QWidget *MainWindow::buildHeader()
{
    auto *header = new QFrame;
    header->setObjectName(QStringLiteral("header"));
    auto *lay = new QHBoxLayout(header);
    lay->setContentsMargins(18, 14, 18, 14);
    lay->setSpacing(14);

    QPixmap logo(QStringLiteral(":/logo.png"));
    if (!logo.isNull()) {
        auto *logoLbl = new QLabel;
        logoLbl->setPixmap(logo.scaledToHeight(38, Qt::SmoothTransformation));
        lay->addWidget(logoLbl);
    } else {
        auto *wordmark = new QLabel(
            QStringLiteral("SMART<span style='color:#2dd4bf'>ENCODER</span>"));
        wordmark->setObjectName(QStringLiteral("wordmark"));
        wordmark->setTextFormat(Qt::RichText);
        lay->addWidget(wordmark);
    }

    auto *sub = new QLabel(QStringLiteral("TRANSCODE · MULTI-CODEC + WAV"));
    sub->setObjectName(QStringLiteral("subLabel"));

    lay->addWidget(sub);
    lay->addStretch(1);
    return header;
}

QWidget *MainWindow::buildQueuePanel()
{
    auto *wrap = new QWidget;
    auto *lay = new QVBoxLayout(wrap);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(10);

    auto *bar = new QHBoxLayout;
    bar->setSpacing(8);
    m_addBtn = new QPushButton(QStringLiteral("+  VIDEOS"));
    setProp(m_addBtn, "primary", "true");
    m_folderBtn = new QPushButton(QStringLiteral("PASTA"));
    m_clearBtn = new QPushButton(QStringLiteral("LIMPAR"));
    setProp(m_clearBtn, "danger", "true");
    m_countLabel = new QLabel(QStringLiteral("0 ficheiros"));
    m_countLabel->setProperty("role", "dim");
    bar->addWidget(m_addBtn);
    bar->addWidget(m_folderBtn);
    bar->addWidget(m_clearBtn);
    bar->addStretch(1);
    bar->addWidget(m_countLabel);
    lay->addLayout(bar);

    m_table = new QTableView;
    m_table->setModel(m_queue);
    m_table->setItemDelegateForColumn(Queue::ColProgress, new ProgressDelegate(this));
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setAlternatingRowColors(true);
    m_table->setShowGrid(false);
    m_table->verticalHeader()->setVisible(false);
    m_table->verticalHeader()->setDefaultSectionSize(34);
    m_table->horizontalHeader()->setHighlightSections(false);
    m_table->horizontalHeader()->setSectionResizeMode(Queue::ColName, QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(Queue::ColState, QHeaderView::Fixed);
    m_table->horizontalHeader()->setSectionResizeMode(Queue::ColProgress, QHeaderView::Fixed);
    m_table->setColumnWidth(Queue::ColState, 130);
    m_table->setColumnWidth(Queue::ColProgress, 190);
    lay->addWidget(m_table, 1);

    auto *hint = new QLabel(QStringLiteral("Arrasta videos ou pastas para aqui"));
    hint->setProperty("role", "dim");
    lay->addWidget(hint);

    connect(m_addBtn, &QPushButton::clicked, this, [this] {
        QString exts;
        for (const QString &e : Tools::videoExtensions())
            exts += "*" + e + " ";
        const QString dir = Settings::instance().lastInputDir();
        const QStringList files = QFileDialog::getOpenFileNames(
            this, QStringLiteral("Adicionar videos"), dir,
            QStringLiteral("Videos (%1);;Todos (*.*)").arg(exts.trimmed()));
        if (!files.isEmpty()) {
            Settings::instance().setLastInputDir(QFileInfo(files.first()).absolutePath());
            addPaths(files);
        }
    });
    connect(m_folderBtn, &QPushButton::clicked, this, [this] {
        const QString dir = QFileDialog::getExistingDirectory(
            this, QStringLiteral("Adicionar pasta"), Settings::instance().lastInputDir());
        if (!dir.isEmpty()) {
            Settings::instance().setLastInputDir(dir);
            addPaths({dir});
        }
    });
    connect(m_clearBtn, &QPushButton::clicked, this, [this] { m_queue->clearAll(); });

    return wrap;
}

QWidget *MainWindow::buildSettingsPanel()
{
    auto *panel = new QFrame;
    panel->setObjectName(QStringLiteral("panel"));
    panel->setMinimumWidth(360);
    auto *lay = new QVBoxLayout(panel);
    lay->setContentsMargins(16, 16, 16, 16);
    lay->setSpacing(10);

    // --- Saida ---
    lay->addWidget(sectionLabel(QStringLiteral("SAIDA")));
    auto *outRow = new QHBoxLayout;
    m_outEdit = new QLineEdit;
    m_outEdit->setPlaceholderText(QStringLiteral("Pasta de saida (criada automaticamente)"));
    auto *outBtn = new QPushButton(QStringLiteral("ESCOLHER"));
    outRow->addWidget(m_outEdit, 1);
    outRow->addWidget(outBtn);
    lay->addLayout(outRow);

    // --- Codec de saida ---
    lay->addSpacing(6);
    lay->addWidget(sectionLabel(QStringLiteral("CODEC DE SAIDA")));
    m_codecCombo = new QComboBox;
    for (const CodecInfo &c : Codecs::all()) {
        QString label = c.name;
        if (c.alpha)
            label += QStringLiteral("  • alpha");
        m_codecCombo->addItem(label, c.id);
    }
    lay->addWidget(m_codecCombo);

    auto *qRow = new QHBoxLayout;
    qRow->addWidget(new QLabel(QStringLiteral("Qualidade")));
    m_qualCombo = new QComboBox;
    m_qualCombo->addItem(QStringLiteral("Normal"), "normal");
    m_qualCombo->addItem(QStringLiteral("Medium"), "medium");
    m_qualCombo->addItem(QStringLiteral("High"), "high");
    qRow->addWidget(m_qualCombo, 1);
    lay->addLayout(qRow);

    m_estLabel = new QLabel(QStringLiteral("Estimativa: —"));
    m_estLabel->setProperty("role", "muted");
    m_estLabel->setWordWrap(true);
    lay->addWidget(m_estLabel);

    // --- Audio ---
    lay->addSpacing(6);
    lay->addWidget(sectionLabel(QStringLiteral("AUDIO (.wav separado)")));
    auto *grid = new QGridLayout;
    grid->setHorizontalSpacing(10);
    grid->setVerticalSpacing(8);
    grid->addWidget(new QLabel(QStringLiteral("Sample Rate")), 0, 0);
    m_srCombo = new QComboBox;
    m_srCombo->addItems({"48000", "44100", "96000"});
    grid->addWidget(m_srCombo, 0, 1);
    grid->addWidget(new QLabel(QStringLiteral("Bit Depth")), 1, 0);
    m_bdCombo = new QComboBox;
    m_bdCombo->addItem(QStringLiteral("16-bit (pcm_s16le)"), "pcm_s16le");
    m_bdCombo->addItem(QStringLiteral("24-bit (pcm_s24le)"), "pcm_s24le");
    m_bdCombo->addItem(QStringLiteral("32-bit (pcm_s32le)"), "pcm_s32le");
    grid->addWidget(m_bdCombo, 1, 1);
    grid->addWidget(new QLabel(QStringLiteral("Modo")), 2, 0);
    m_audioModeCombo = new QComboBox;
    m_audioModeCombo->addItem(QStringLiteral("Embebido no video"), "embed");
    m_audioModeCombo->addItem(QStringLiteral("Separado (.wav)"), "separate");
    grid->addWidget(m_audioModeCombo, 2, 1);
    grid->setColumnStretch(1, 1);
    lay->addLayout(grid);

    // --- Dependencias / NotchLC ---
    lay->addSpacing(6);
    lay->addWidget(sectionLabel(QStringLiteral("DEPENDENCIAS")));
    m_ffmpegStatus = new QLabel;
    lay->addWidget(m_ffmpegStatus);
    m_notchStatus = new QLabel;
    m_notchStatus->setWordWrap(true);
    lay->addWidget(m_notchStatus);

    auto *hint = new QLabel(QStringLiteral(
        "Regra de ouro: HAP e NotchLC geram sempre video + .wav separados. "
        "Nos outros codecs o audio vai embebido por defeito (ou separado, a tua escolha). "
        "NotchLC usa o codec nativo da Notch (VfW); sem ele, fallback ProRes 422 HQ."));
    hint->setProperty("role", "dim");
    hint->setWordWrap(true);
    lay->addWidget(hint);

    lay->addStretch(1);

    // Ligacoes.
    connect(outBtn, &QPushButton::clicked, this, &MainWindow::chooseOutput);
    connect(m_codecCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) { onCodecChanged(); });
    connect(m_audioModeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) {
                if (m_audioModeCombo->isEnabled())
                    Settings::instance().setAudioMode(m_audioModeCombo->currentData().toString());
                updateEstimate();
            });
    connect(m_qualCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) {
        Settings::instance().setQuality(m_qualCombo->currentData().toString());
        updateEstimate();
    });
    connect(m_srCombo, &QComboBox::currentTextChanged, this, [this](const QString &v) {
        Settings::instance().setSampleRate(v);
        updateEstimate();
    });
    connect(m_bdCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) {
        Settings::instance().setBitDepth(m_bdCombo->currentData().toString());
        updateEstimate();
    });
    connect(m_outEdit, &QLineEdit::editingFinished, this,
            [this] { Settings::instance().setOutputDir(m_outEdit->text()); });

    auto *scroll = new QScrollArea;
    scroll->setObjectName(QStringLiteral("settingsScroll"));
    scroll->setWidget(panel);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setMinimumWidth(380);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    return scroll;
}

void MainWindow::onCodecChanged()
{
    const QString id = m_codecCombo->currentData().toString();
    Settings::instance().setCodec(id);
    const CodecInfo *ci = Codecs::find(id);
    m_qualCombo->setEnabled(ci && ci->honorsQuality);

    // HAP e NotchLC -> audio sempre separado (bloqueado). Outros: escolha do utilizador.
    if (m_audioModeCombo) {
        const bool forced = Codecs::forcesSeparateAudio(id);
        m_audioModeCombo->blockSignals(true);
        if (forced) {
            const int si = m_audioModeCombo->findData("separate");
            m_audioModeCombo->setCurrentIndex(si >= 0 ? si : 1);
        } else {
            const int si = m_audioModeCombo->findData(Settings::instance().audioMode());
            m_audioModeCombo->setCurrentIndex(si >= 0 ? si : 0);
        }
        m_audioModeCombo->setEnabled(!forced);
        m_audioModeCombo->blockSignals(false);
    }

    refreshNotchStatus();
    updateEstimate();
}

void MainWindow::updateEstimate()
{
    if (!m_estLabel || !m_codecCombo || !m_qualCombo)
        return;
    if (m_queue->count() == 0) {
        m_estLabel->setText(QStringLiteral("Estimativa: —"));
        return;
    }
    double a = 0.0, v = 0.0;
    m_queue->estimate(m_codecCombo->currentData().toString(),
                      m_qualCombo->currentData().toString(), a, v);
    m_estLabel->setText(
        QStringLiteral("Estimativa: audio ~%1 MB  ·  video ~%2 MB  (total ~%3 MB)")
            .arg(a, 0, 'f', a < 100 ? 1 : 0)
            .arg(v, 0, 'f', v < 100 ? 1 : 0)
            .arg(a + v, 0, 'f', 0));
}

QWidget *MainWindow::buildActionsBar()
{
    auto *wrap = new QWidget;
    auto *lay = new QHBoxLayout(wrap);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(10);

    m_overall = new QProgressBar;
    m_overall->setMaximum(1);
    m_overall->setValue(0);
    m_overall->setTextVisible(false);
    lay->addWidget(m_overall, 1);

    m_cancelBtn = new QPushButton(QStringLiteral("CANCELAR"));
    setProp(m_cancelBtn, "danger", "true");
    m_cancelBtn->setEnabled(false);
    m_convertBtn = new QPushButton(QStringLiteral("CONVERTER"));
    setProp(m_convertBtn, "primary", "true");
    m_convertBtn->setMinimumWidth(160);
    lay->addWidget(m_cancelBtn);
    lay->addWidget(m_convertBtn);

    connect(m_convertBtn, &QPushButton::clicked, this, &MainWindow::startConvert);
    connect(m_cancelBtn, &QPushButton::clicked, this, &MainWindow::cancelConvert);
    return wrap;
}

QWidget *MainWindow::buildLogPanel()
{
    m_log = new QPlainTextEdit;
    m_log->setObjectName(QStringLiteral("log"));
    m_log->setReadOnly(true);
    m_log->setMaximumHeight(170);
    m_log->setMinimumHeight(110);
    return m_log;
}

void MainWindow::loadSettings()
{
    const Settings &c = Settings::instance();
    m_outEdit->setText(c.outputDir());
    int cdi = m_codecCombo->findData(c.codec());
    m_codecCombo->setCurrentIndex(cdi >= 0 ? cdi : 0);
    int qi = m_qualCombo->findData(c.quality());
    m_qualCombo->setCurrentIndex(qi >= 0 ? qi : 1);
    m_srCombo->setCurrentText(c.sampleRate());
    int bdi = m_bdCombo->findData(c.bitDepth());
    m_bdCombo->setCurrentIndex(bdi >= 0 ? bdi : 1);
    int ami = m_audioModeCombo->findData(c.audioMode());
    m_audioModeCombo->setCurrentIndex(ami >= 0 ? ami : 0);
    onCodecChanged();
}

void MainWindow::refreshFfmpegStatus()
{
    const QString ff = Tools::resolve("ffmpeg", Settings::instance().ffmpegPath());
    if (!ff.isEmpty()) {
        m_ffmpegStatus->setText(QStringLiteral("✔  FFmpeg detetado"));
        m_ffmpegStatus->setProperty("role", "ok");
    } else {
        m_ffmpegStatus->setText(QStringLiteral("✖  FFmpeg nao encontrado"));
        m_ffmpegStatus->setProperty("role", "danger");
    }
    m_ffmpegStatus->style()->unpolish(m_ffmpegStatus);
    m_ffmpegStatus->style()->polish(m_ffmpegStatus);
}

void MainWindow::refreshNotchStatus()
{
    if (!m_notchStatus)
        return;
    if (Tools::notchNativeAvailable()) {
        m_notchStatus->setText(QStringLiteral("✔  NotchLC nativo detetado (codec VfW)"));
        m_notchStatus->setProperty("role", "ok");
    } else {
        m_notchStatus->setText(QStringLiteral(
            "•  NotchLC nativo ausente — instala o plugin QuickTime/AVI da Notch (fallback ProRes)"));
        m_notchStatus->setProperty("role", "dim");
    }
    m_notchStatus->style()->unpolish(m_notchStatus);
    m_notchStatus->style()->polish(m_notchStatus);
}

void MainWindow::refreshCount()
{
    const int n = m_queue->count();
    m_countLabel->setText(QStringLiteral("%1 ficheiro%2").arg(n).arg(n == 1 ? "" : "s"));
    updateEstimate();
}

void MainWindow::enqueue(const QStringList &paths)
{
    addPaths(paths);
}

void MainWindow::requestStart()
{
    startConvert();
}

void MainWindow::addPaths(const QStringList &paths)
{
    int added = 0;
    for (const QString &p : paths)
        added += m_queue->addPath(p);
    refreshCount();
    if (added > 0)
        statusBar()->showMessage(QStringLiteral("Adicionados %1 ficheiro(s).").arg(added));
}

void MainWindow::chooseOutput()
{
    const QString dir = QFileDialog::getExistingDirectory(
        this, QStringLiteral("Pasta de saida"), m_outEdit->text());
    if (!dir.isEmpty()) {
        m_outEdit->setText(dir);
        Settings::instance().setOutputDir(dir);
    }
}

void MainWindow::startConvert()
{
    if (m_queue->count() == 0) {
        m_log->appendPlainText(QStringLiteral("! Lista vazia. Adiciona ficheiros primeiro."));
        return;
    }
    if (Tools::resolve("ffmpeg", Settings::instance().ffmpegPath()).isEmpty()) {
        m_log->appendPlainText(QStringLiteral("! FFmpeg nao encontrado. Instala-o ou coloca-o em deps\\."));
        return;
    }
    QString out = m_outEdit->text().trimmed();
    if (out.isEmpty()) {
        // Default: ao lado do primeiro input.
        const QString first = m_queue->index(0, 0).data(Queue::PathRole).toString();
        out = QFileInfo(first).absolutePath() + "/SmartEncoder_out";
        m_outEdit->setText(out);
    }
    Settings::instance().setOutputDir(out);
    Settings::instance().setSampleRate(m_srCombo->currentText());
    Settings::instance().setBitDepth(m_bdCombo->currentData().toString());
    Settings::instance().setCodec(m_codecCombo->currentData().toString());
    Settings::instance().setQuality(m_qualCombo->currentData().toString());
    if (m_audioModeCombo->isEnabled())
        Settings::instance().setAudioMode(m_audioModeCombo->currentData().toString());

    m_log->clear();
    m_log->appendPlainText(QStringLiteral("== Inicio: %1 ficheiro(s) ==").arg(m_queue->count()));
    m_queue->start(out);
}

void MainWindow::cancelConvert()
{
    m_cancelBtn->setEnabled(false);
    m_log->appendPlainText(QStringLiteral("! A cancelar..."));
    m_queue->cancel();
}

void MainWindow::setRunning(bool running)
{
    m_convertBtn->setEnabled(!running);
    m_cancelBtn->setEnabled(running);
    m_addBtn->setEnabled(!running);
    m_folderBtn->setEnabled(!running);
    m_clearBtn->setEnabled(!running);
}

void MainWindow::dragEnterEvent(QDragEnterEvent *e)
{
    if (e->mimeData()->hasUrls())
        e->acceptProposedAction();
}

void MainWindow::dropEvent(QDropEvent *e)
{
    QStringList paths;
    const auto urls = e->mimeData()->urls();
    for (const QUrl &u : urls) {
        const QString local = u.toLocalFile();
        if (!local.isEmpty())
            paths << local;
    }
    if (!paths.isEmpty())
        addPaths(paths);
}
