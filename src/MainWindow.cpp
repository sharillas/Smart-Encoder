#include "MainWindow.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>
#include <QProcess>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QItemSelectionModel>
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
#include <QTabWidget>
#include <QTableView>
#include <QUrl>
#include <QVBoxLayout>

#include "WinDark.h"
#include "core/Codecs.h"
#include "core/Downloader.h"
#include "core/Queue.h"
#include "core/Settings.h"
#include "core/UpdateChecker.h"
#include <QDesktopServices>
#include <QTimer>
#include "core/SysMonitor.h"
#include "core/Tools.h"
#include "ui/CollapsibleSection.h"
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

    m_downloader = new Downloader(this);

    auto *tabs = new QTabWidget;
    tabs->setObjectName(QStringLiteral("tabs"));
    tabs->addTab(buildConvertTab(), QStringLiteral("CONVERTER"));
    tabs->addTab(buildDownloadTab(), QStringLiteral("DOWNLOAD"));
    root->addWidget(tabs, 1);

    setCentralWidget(central);
    statusBar()->showMessage(QStringLiteral("Pronto."));

    // Footer: monitor de CPU / RAM / GPU.
    m_sysLabel = new QLabel(QStringLiteral("CPU —  ·  RAM —  ·  GPU —"));
    m_sysLabel->setObjectName(QStringLiteral("sysLabel"));
    statusBar()->addPermanentWidget(m_sysLabel);
    m_sysMon = new SysMonitor(this);
    connect(m_sysMon, &SysMonitor::sample, this, [this](int cpu, int ram, int gpu) {
        m_sysLabel->setText(QStringLiteral("CPU %1%  ·  RAM %2%  ·  GPU %3")
                                .arg(cpu).arg(ram)
                                .arg(gpu < 0 ? QStringLiteral("—") : QStringLiteral("%1%").arg(gpu)));
    });
    m_sysMon->start(1500);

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

    // Sinais do downloader.
    connect(m_downloader, &Downloader::log, this, [this](const QString &l) {
        m_dlLog->appendPlainText(l);
    });
    connect(m_downloader, &Downloader::progress, this, [this](int p) {
        m_dlProgress->setValue(p);
    });
    connect(m_downloader, &Downloader::finished, this,
            [this](bool ok, const QStringList &files) {
                m_dlBtn->setEnabled(true);
                m_dlCancelBtn->setEnabled(false);
                if (ok) {
                    int added = 0;
                    for (const QString &f : files) {
                        if (Tools::isVideoFile(f))
                            added += m_queue->addPath(f);
                    }
                    m_dlLog->appendPlainText(
                        QStringLiteral("== Download concluido: %1 ficheiro(s); %2 adicionado(s) a fila ==")
                            .arg(files.size()).arg(added));
                    if (added > 0) {
                        refreshCount();
                        statusBar()->showMessage(
                            QStringLiteral("%1 ficheiro(s) adicionados a fila de conversao.").arg(added));
                    }
                } else {
                    m_dlLog->appendPlainText(QStringLiteral("== Download terminado com erros =="));
                }
            });
}

void MainWindow::showEvent(QShowEvent *e)
{
    QMainWindow::showEvent(e);
    static bool once = false;
    if (!once) {
        once = true;
        enableDarkTitleBar(winId());

        // Verificacao de nova versao (se houver internet; falha em silencio).
        m_updater = new UpdateChecker(this);
        connect(m_updater, &UpdateChecker::updateAvailable, this,
                [this](const QString &ver, const QString &url) {
                    if (!m_updateLabel)
                        return;
                    m_updateLabel->setText(
                        QStringLiteral("<a href=\"%1\" style=\"color:#2dd4bf;text-decoration:none;\">"
                                       "⬆ Nova versao v%2 — descarregar</a>")
                            .arg(url, ver));
                    m_updateLabel->setVisible(true);
                    statusBar()->showMessage(
                        QStringLiteral("Nova versao v%1 disponivel no GitHub.").arg(ver));
                });
        QTimer::singleShot(1500, this,
                           [this] { m_updater->check(QApplication::applicationVersion()); });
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

    // Aviso de nova versao (escondido ate haver update).
    m_updateLabel = new QLabel;
    m_updateLabel->setObjectName(QStringLiteral("updateLabel"));
    m_updateLabel->setTextFormat(Qt::RichText);
    m_updateLabel->setOpenExternalLinks(true);
    m_updateLabel->setVisible(false);
    lay->addWidget(m_updateLabel);

    return header;
}

QWidget *MainWindow::buildConvertTab()
{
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
    return bodyWrap;
}

QWidget *MainWindow::buildDownloadTab()
{
    auto *wrap = new QWidget;
    auto *lay = new QVBoxLayout(wrap);
    lay->setContentsMargins(16, 16, 16, 12);
    lay->setSpacing(10);

    lay->addWidget(sectionLabel(QStringLiteral("URLs (YouTube, Vimeo, Instagram, ...)")));
    m_urlEdit = new QPlainTextEdit;
    m_urlEdit->setPlaceholderText(QStringLiteral("Cola um ou mais links (um por linha)"));
    m_urlEdit->setMaximumHeight(120);
    lay->addWidget(m_urlEdit);

    auto *row = new QHBoxLayout;
    row->addWidget(new QLabel(QStringLiteral("Formato")));
    m_dlFormatCombo = new QComboBox;
    m_dlFormatCombo->addItem(QStringLiteral("Video + audio (.mp4)"), "both");
    m_dlFormatCombo->addItem(QStringLiteral("So audio (.wav)"), "audio");
    m_dlFormatCombo->addItem(QStringLiteral("So video"), "video");
    row->addWidget(m_dlFormatCombo, 1);
    row->addWidget(new QLabel(QStringLiteral("Resolucao")));
    m_dlResCombo = new QComboBox;
    m_dlResCombo->addItem(QStringLiteral("Maxima"), "max");
    m_dlResCombo->addItem(QStringLiteral("2160p (4K)"), "2160");
    m_dlResCombo->addItem(QStringLiteral("1440p"), "1440");
    m_dlResCombo->addItem(QStringLiteral("1080p"), "1080");
    m_dlResCombo->addItem(QStringLiteral("720p"), "720");
    m_dlResCombo->addItem(QStringLiteral("480p"), "480");
    row->addWidget(m_dlResCombo, 1);
    lay->addLayout(row);

    auto *outRow = new QHBoxLayout;
    m_dlOutEdit = new QLineEdit;
    m_dlOutEdit->setPlaceholderText(QStringLiteral("Pasta de downloads"));
    auto *dlOutBtn = new QPushButton(QStringLiteral("ESCOLHER"));
    outRow->addWidget(m_dlOutEdit, 1);
    outRow->addWidget(dlOutBtn);
    lay->addLayout(outRow);

    auto *actRow = new QHBoxLayout;
    m_dlProgress = new QProgressBar;
    m_dlProgress->setRange(0, 100);
    m_dlProgress->setValue(0);
    actRow->addWidget(m_dlProgress, 1);
    m_dlClearBtn = new QPushButton(QStringLiteral("LIMPAR"));
    m_dlCancelBtn = new QPushButton(QStringLiteral("CANCELAR"));
    setProp(m_dlCancelBtn, "danger", "true");
    m_dlCancelBtn->setEnabled(false);
    m_dlBtn = new QPushButton(QStringLiteral("DESCARREGAR"));
    setProp(m_dlBtn, "primary", "true");
    m_dlBtn->setMinimumWidth(160);
    actRow->addWidget(m_dlClearBtn);
    actRow->addWidget(m_dlCancelBtn);
    actRow->addWidget(m_dlBtn);
    lay->addLayout(actRow);

    auto *hint = new QLabel(QStringLiteral(
        "Os ficheiros descarregados sao adicionados automaticamente a fila de conversao. "
        "Usa apenas para conteudo a que tens direito, respeitando os termos de cada plataforma."));
    hint->setProperty("role", "dim");
    hint->setWordWrap(true);
    lay->addWidget(hint);

    m_dlLog = new QPlainTextEdit;
    m_dlLog->setObjectName(QStringLiteral("log"));
    m_dlLog->setReadOnly(true);
    m_dlLog->setMinimumHeight(150);
    lay->addWidget(m_dlLog, 1);

    if (Tools::ytdlp().isEmpty()) {
        m_dlBtn->setEnabled(false);
        m_dlLog->appendPlainText(QStringLiteral("! yt-dlp nao encontrado junto ao Smart Encoder."));
    }

    connect(dlOutBtn, &QPushButton::clicked, this, &MainWindow::chooseDownloadDir);
    connect(m_dlFormatCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) {
                Settings::instance().setDownloadFormat(m_dlFormatCombo->currentData().toString());
                // Resolucao nao se aplica a "so audio"
                m_dlResCombo->setEnabled(m_dlFormatCombo->currentData().toString() != "audio");
            });
    connect(m_dlResCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) { Settings::instance().setDownloadRes(m_dlResCombo->currentData().toString()); });
    connect(m_dlOutEdit, &QLineEdit::editingFinished, this,
            [this] { Settings::instance().setDownloadDir(m_dlOutEdit->text()); });
    connect(m_dlBtn, &QPushButton::clicked, this, &MainWindow::startDownload);
    connect(m_dlCancelBtn, &QPushButton::clicked, this, [this] {
        m_dlCancelBtn->setEnabled(false);
        m_downloader->cancel();
    });
    connect(m_dlClearBtn, &QPushButton::clicked, this, [this] {
        m_urlEdit->clear();
        m_dlLog->clear();
        m_dlProgress->setValue(0);
        m_urlEdit->setFocus();
    });

    const int dfi = m_dlFormatCombo->findData(Settings::instance().downloadFormat());
    m_dlFormatCombo->setCurrentIndex(dfi >= 0 ? dfi : 0);
    const int dri = m_dlResCombo->findData(Settings::instance().downloadRes());
    m_dlResCombo->setCurrentIndex(dri >= 0 ? dri : 0);
    m_dlResCombo->setEnabled(m_dlFormatCombo->currentData().toString() != "audio");
    return wrap;
}

void MainWindow::chooseDownloadDir()
{
    const QString dir = QFileDialog::getExistingDirectory(
        this, QStringLiteral("Pasta de downloads"), m_dlOutEdit->text());
    if (!dir.isEmpty()) {
        m_dlOutEdit->setText(dir);
        Settings::instance().setDownloadDir(dir);
    }
}

void MainWindow::startDownload()
{
    if (!m_downloader)
        return;
    QStringList urls;
    for (const QString &l : m_urlEdit->toPlainText().split('\n', Qt::SkipEmptyParts)) {
        const QString u = l.trimmed();
        if (!u.isEmpty())
            urls << u;
    }
    if (urls.isEmpty()) {
        m_dlLog->appendPlainText(QStringLiteral("! Cola pelo menos um URL."));
        return;
    }
    if (Tools::ytdlp().isEmpty()) {
        m_dlLog->appendPlainText(QStringLiteral("! yt-dlp nao encontrado."));
        return;
    }
    QString out = m_dlOutEdit->text().trimmed();
    if (out.isEmpty()) {
        out = QDir::homePath() + "/SmartEncoder_downloads";
        m_dlOutEdit->setText(out);
    }
    Settings::instance().setDownloadDir(out);

    m_dlLog->clear();
    m_dlProgress->setValue(0);
    m_dlBtn->setEnabled(false);
    m_dlCancelBtn->setEnabled(true);
    m_dlLog->appendPlainText(QStringLiteral("== Download: %1 URL(s) -> %2 ==").arg(urls.size()).arg(out));
    m_downloader->start(urls, out, m_dlFormatCombo->currentData().toString(),
                        m_dlResCombo->currentData().toString());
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
        const QString imgs =
            QStringLiteral("*.tif *.tiff *.png *.jpg *.jpeg *.bmp *.tga *.dpx *.exr");
        const QString dir = Settings::instance().lastInputDir();
        const QStringList files = QFileDialog::getOpenFileNames(
            this, QStringLiteral("Adicionar videos ou sequencias de imagens"), dir,
            QStringLiteral("Media (%1 %2);;Videos (%1);;Sequencias de imagens (%2);;Todos (*.*)")
                .arg(exts.trimmed(), imgs));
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

    // Atualiza a seccao INFO DO FICHEIRO conforme a selecao na fila.
    connect(m_table->selectionModel(), &QItemSelectionModel::selectionChanged, this,
            [this](const QItemSelection &, const QItemSelection &) {
                const auto sel = m_table->selectionModel()->selectedRows();
                updateFileInfo(sel.isEmpty() ? QString()
                                             : sel.first().data(Queue::PathRole).toString());
            });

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

    // --- PRESETS (chips rapidos) ---
    lay->addWidget(sectionLabel(QStringLiteral("PRESETS")));
    auto *presetRow = new QHBoxLayout;
    presetRow->setSpacing(6);
    struct Preset { const char *label; const char *codec; const char *qual; };
    const QVector<Preset> presets = {
        {"NotchLC", "notchlc", "high"},
        {"HAP", "hap", "medium"},
        {"DXV", "dxv", "medium"},
        {"ProRes", "prores_hq", "high"},
        {"H.264", "h264", "medium"},
    };
    for (const Preset &pr : presets) {
        auto *chip = new QPushButton(QString::fromLatin1(pr.label));
        chip->setProperty("chip", "true");
        chip->setCursor(Qt::PointingHandCursor);
        const QString cod = QString::fromLatin1(pr.codec);
        const QString qal = QString::fromLatin1(pr.qual);
        connect(chip, &QPushButton::clicked, this, [this, cod, qal] { applyPreset(cod, qal); });
        presetRow->addWidget(chip);
    }
    presetRow->addStretch(1);
    lay->addLayout(presetRow);

    // --- SAIDA ---
    lay->addSpacing(2);
    lay->addWidget(sectionLabel(QStringLiteral("SAIDA")));
    auto *outRow = new QHBoxLayout;
    m_outEdit = new QLineEdit;
    m_outEdit->setPlaceholderText(QStringLiteral("Pasta de saida (criada automaticamente)"));
    auto *outBtn = new QPushButton(QStringLiteral("ESCOLHER"));
    outRow->addWidget(m_outEdit, 1);
    outRow->addWidget(outBtn);
    lay->addLayout(outRow);

    // --- Seccao VIDEO (recolhivel) ---
    auto *vidSec = new CollapsibleSection(QStringLiteral("VIDEO"), true);
    {
        auto *g = new QGridLayout;
        g->setHorizontalSpacing(10);
        g->setVerticalSpacing(8);
        g->addWidget(new QLabel(QStringLiteral("Codec")), 0, 0);
        m_codecCombo = new QComboBox;
        for (const CodecInfo &c : Codecs::all()) {
            QString label = c.name;
            if (c.alpha)
                label += QStringLiteral("  • alpha");
            m_codecCombo->addItem(label, c.id);
        }
        g->addWidget(m_codecCombo, 0, 1);
        g->addWidget(new QLabel(QStringLiteral("Qualidade")), 1, 0);
        m_qualCombo = new QComboBox;
        m_qualCombo->addItem(QStringLiteral("Normal"), "normal");
        m_qualCombo->addItem(QStringLiteral("Medium"), "medium");
        m_qualCombo->addItem(QStringLiteral("High"), "high");
        m_qualCombo->setToolTip(QStringLiteral(
            "HAP, DXV, NotchLC e Sequencia TIFF usam a sua qualidade nativa constante, "
            "por isso o seletor fica desativado nesses codecs. Em H.264/H.265/AV1/ProRes "
            "e ajustavel."));
        g->addWidget(m_qualCombo, 1, 1);
        g->addWidget(new QLabel(QStringLiteral("FPS de saida")), 2, 0);
        m_fpsCombo = new QComboBox;
        m_fpsCombo->addItem(QStringLiteral("Original"), "original");
        for (const QString &f : {QStringLiteral("24"), QStringLiteral("25"), QStringLiteral("30"),
                                 QStringLiteral("50"), QStringLiteral("60")})
            m_fpsCombo->addItem(f + QStringLiteral(" fps"), f);
        g->addWidget(m_fpsCombo, 2, 1);
        g->addWidget(new QLabel(QStringLiteral("FPS entrada (seq.)")), 3, 0);
        m_importFpsCombo = new QComboBox;
        for (const QString &f : {QStringLiteral("24"), QStringLiteral("25"), QStringLiteral("30"),
                                 QStringLiteral("50"), QStringLiteral("60")})
            m_importFpsCombo->addItem(f + QStringLiteral(" fps"), f);
        m_importFpsCombo->setToolTip(QStringLiteral(
            "Frame rate de entrada para sequencias de imagens (TIFF/PNG numerados)."));
        g->addWidget(m_importFpsCombo, 3, 1);
        g->setColumnStretch(1, 1);
        auto *vw = new QVBoxLayout;
        vw->setSpacing(8);
        vw->addLayout(g);
        m_estLabel = new QLabel(QStringLiteral("Estimativa: —"));
        m_estLabel->setProperty("role", "muted");
        m_estLabel->setWordWrap(true);
        vw->addWidget(m_estLabel);
        vidSec->setContentLayout(vw);
    }
    lay->addWidget(vidSec);

    // --- Seccao AUDIO (recolhivel) ---
    auto *audSec = new CollapsibleSection(QStringLiteral("AUDIO"), true);
    {
        auto *g = new QGridLayout;
        g->setHorizontalSpacing(10);
        g->setVerticalSpacing(8);
        g->addWidget(new QLabel(QStringLiteral("Modo")), 0, 0);
        m_audioModeCombo = new QComboBox;
        m_audioModeCombo->addItem(QStringLiteral("Embebido no video"), "embed");
        m_audioModeCombo->addItem(QStringLiteral("Separado (.wav)"), "separate");
        g->addWidget(m_audioModeCombo, 0, 1);
        g->addWidget(new QLabel(QStringLiteral("Sample Rate")), 1, 0);
        m_srCombo = new QComboBox;
        m_srCombo->addItems({"48000", "44100", "96000"});
        g->addWidget(m_srCombo, 1, 1);
        g->addWidget(new QLabel(QStringLiteral("Bit Depth")), 2, 0);
        m_bdCombo = new QComboBox;
        m_bdCombo->addItem(QStringLiteral("16-bit (pcm_s16le)"), "pcm_s16le");
        m_bdCombo->addItem(QStringLiteral("24-bit (pcm_s24le)"), "pcm_s24le");
        m_bdCombo->addItem(QStringLiteral("32-bit (pcm_s32le)"), "pcm_s32le");
        g->addWidget(m_bdCombo, 2, 1);
        g->setColumnStretch(1, 1);
        auto *aw = new QVBoxLayout;
        aw->addLayout(g);
        audSec->setContentLayout(aw);
    }
    lay->addWidget(audSec);

    // --- Seccao COR (profundidade / gama / espaco + deband) ---
    auto *colSec = new CollapsibleSection(QStringLiteral("COR"), false);
    {
        auto *g = new QGridLayout;
        g->setHorizontalSpacing(10);
        g->setVerticalSpacing(8);
        g->addWidget(new QLabel(QStringLiteral("Profundidade")), 0, 0);
        m_bitsCombo = new QComboBox;
        m_bitsCombo->addItem(QStringLiteral("Original"), "orig");
        m_bitsCombo->addItem(QStringLiteral("8-bit"), "8");
        m_bitsCombo->addItem(QStringLiteral("10-bit"), "10");
        g->addWidget(m_bitsCombo, 0, 1);
        g->addWidget(new QLabel(QStringLiteral("Gama (range)")), 1, 0);
        m_rangeCombo = new QComboBox;
        m_rangeCombo->addItem(QStringLiteral("Original"), "orig");
        m_rangeCombo->addItem(QStringLiteral("Completa (RGB full / PC)"), "full");
        m_rangeCombo->addItem(QStringLiteral("Limitada (TV / 16-235)"), "limited");
        g->addWidget(m_rangeCombo, 1, 1);
        g->addWidget(new QLabel(QStringLiteral("Espaco de cor")), 2, 0);
        m_cspaceCombo = new QComboBox;
        m_cspaceCombo->addItem(QStringLiteral("Original"), "orig");
        m_cspaceCombo->addItem(QStringLiteral("BT.709 (HD)"), "bt709");
        g->addWidget(m_cspaceCombo, 2, 1);
        g->setColumnStretch(1, 1);
        auto *cw = new QVBoxLayout;
        cw->setSpacing(8);
        cw->addLayout(g);
        m_debandCheck = new QCheckBox(QStringLiteral("Reduzir banding (degrades)"));
        cw->addWidget(m_debandCheck);
        auto *cHint = new QLabel(QStringLiteral(
            "10-bit so em H.265 / AV1 / ProRes / TIFF. \"Reduzir banding\" suaviza "
            "degrades cortados (ex.: videos sacados do LinkedIn)."));
        cHint->setProperty("role", "dim");
        cHint->setWordWrap(true);
        cw->addWidget(cHint);
        colSec->setContentLayout(cw);
    }
    lay->addWidget(colSec);

    // --- Seccao INFO DO FICHEIRO (ffprobe, atualiza com a selecao) ---
    auto *infoSec = new CollapsibleSection(QStringLiteral("INFO DO FICHEIRO"), true);
    {
        auto *iw = new QVBoxLayout;
        m_infoText = new QPlainTextEdit;
        m_infoText->setObjectName(QStringLiteral("infoText"));
        m_infoText->setReadOnly(true);
        m_infoText->setMinimumHeight(150);
        m_infoText->setPlainText(QStringLiteral("Seleciona um ficheiro na lista para ver os metadados."));
        iw->addWidget(m_infoText);
        infoSec->setContentLayout(iw);
    }
    lay->addWidget(infoSec);

    // --- Seccao DEPENDENCIAS (recolhivel, fechada por defeito) ---
    auto *depSec = new CollapsibleSection(QStringLiteral("DEPENDENCIAS"), false);
    {
        auto *dw = new QVBoxLayout;
        dw->setSpacing(6);
        m_ffmpegStatus = new QLabel;
        dw->addWidget(m_ffmpegStatus);
        m_notchStatus = new QLabel;
        m_notchStatus->setWordWrap(true);
        dw->addWidget(m_notchStatus);
        auto *hint = new QLabel(QStringLiteral(
            "Regra de ouro: HAP, DXV e NotchLC geram sempre video + .wav separados. "
            "Nos outros codecs o audio vai embebido por defeito (ou separado). "
            "NotchLC usa o codec nativo da Notch (VfW); sem ele, fallback ProRes 422 HQ."));
        hint->setProperty("role", "dim");
        hint->setWordWrap(true);
        dw->addWidget(hint);
        depSec->setContentLayout(dw);
    }
    lay->addWidget(depSec);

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
    connect(m_fpsCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) {
        Settings::instance().setOutputFps(m_fpsCombo->currentData().toString());
        updateEstimate();
    });
    connect(m_importFpsCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) {
        Settings::instance().setImportFps(m_importFpsCombo->currentData().toString());
    });
    connect(m_srCombo, &QComboBox::currentTextChanged, this, [this](const QString &v) {
        Settings::instance().setSampleRate(v);
        updateEstimate();
    });
    connect(m_bdCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) {
        Settings::instance().setBitDepth(m_bdCombo->currentData().toString());
        updateEstimate();
    });
    connect(m_bitsCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) {
        Settings::instance().setOutputBits(m_bitsCombo->currentData().toString());
    });
    connect(m_rangeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) {
        Settings::instance().setColorRange(m_rangeCombo->currentData().toString());
    });
    connect(m_cspaceCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) {
        Settings::instance().setColorSpace(m_cspaceCombo->currentData().toString());
    });
    connect(m_debandCheck, &QCheckBox::toggled, this,
            [this](bool on) { Settings::instance().setDeband(on); });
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

    if (m_convertBtn)
        m_convertBtn->setText(id == QLatin1String("dxv_alpha")
                                  ? QStringLiteral("ABRIR NO ALLEY")
                                  : QStringLiteral("CONVERTER"));

    refreshNotchStatus();
    updateEstimate();
}

void MainWindow::updateEstimate()
{
    if (!m_estLabel || !m_codecCombo || !m_qualCombo)
        return;
    if (m_codecCombo->currentData().toString() == QLatin1String("dxv_alpha")) {
        m_estLabel->setText(QStringLiteral("DXV Alpha: abre no Resolume Alley (sem estimativa)."));
        return;
    }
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
    int fi = m_fpsCombo->findData(c.outputFps());
    m_fpsCombo->setCurrentIndex(fi >= 0 ? fi : 0);
    int ifi = m_importFpsCombo->findData(c.importFps());
    m_importFpsCombo->setCurrentIndex(ifi >= 0 ? ifi : m_importFpsCombo->findData("60"));
    int bi = m_bitsCombo->findData(c.outputBits());
    m_bitsCombo->setCurrentIndex(bi >= 0 ? bi : 0);
    int ri = m_rangeCombo->findData(c.colorRange());
    m_rangeCombo->setCurrentIndex(ri >= 0 ? ri : 0);
    int si = m_cspaceCombo->findData(c.colorSpace());
    m_cspaceCombo->setCurrentIndex(si >= 0 ? si : 0);
    m_debandCheck->setChecked(c.deband());
    if (m_dlOutEdit)
        m_dlOutEdit->setText(c.downloadDir());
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
    const int added = m_queue->addBatch(paths);
    refreshCount();
    if (added > 0) {
        statusBar()->showMessage(QStringLiteral("Adicionados %1 ficheiro(s).").arg(added));
        // Seleciona o primeiro (mostra a info) se nada estiver selecionado.
        if (m_table && m_table->selectionModel()->selectedRows().isEmpty() && m_queue->count() > 0)
            m_table->selectRow(0);
    }
}

QString MainWindow::fileInfoText(const QString &path)
{
    if (path.isEmpty() || !QFileInfo::exists(path))
        return QString();
    const QString ffprobe = Tools::resolve("ffprobe", Settings::instance().ffprobePath());
    if (ffprobe.isEmpty())
        return QStringLiteral("ffprobe nao encontrado.");
    QProcess p;
#ifdef Q_OS_WIN
    p.setCreateProcessArgumentsModifier(
        [](QProcess::CreateProcessArguments *a) { a->flags |= 0x08000000; });
#endif
    p.start(ffprobe, {"-v", "quiet", "-print_format", "json",
                      "-show_format", "-show_streams", path});
    if (!p.waitForStarted(3000) || !p.waitForFinished(15000))
        return QStringLiteral("Nao foi possivel ler os metadados.");
    const QJsonDocument doc = QJsonDocument::fromJson(p.readAllStandardOutput());
    if (!doc.isObject())
        return QStringLiteral("Metadados indisponiveis.");
    const QJsonObject root = doc.object();

    auto human = [](qint64 bytes) -> QString {
        double b = double(bytes);
        const char *u[] = {"B", "KB", "MB", "GB", "TB"};
        int i = 0;
        while (b >= 1024.0 && i < 4) { b /= 1024.0; ++i; }
        return QString::number(b, 'f', b < 10 ? 2 : 1) + " " + u[i];
    };
    auto fpsOf = [](const QString &rate) -> QString {
        const auto parts = rate.split('/');
        if (parts.size() == 2 && parts[1].toDouble() > 0)
            return QString::number(parts[0].toDouble() / parts[1].toDouble(), 'f', 3) + " fps";
        return rate;
    };
    auto tagsOf = [](const QJsonObject &o, QString &t) {
        const QJsonObject tags = o.value("tags").toObject();
        for (auto it = tags.begin(); it != tags.end(); ++it)
            t += "  " + it.key() + ": " + it.value().toVariant().toString() + "\n";
    };

    QString t;
    t += "=== GENERAL ===\n";
    t += "Ficheiro:  " + QFileInfo(path).fileName() + "\n";
    const QJsonObject fmt = root.value("format").toObject();
    if (!fmt.isEmpty()) {
        t += "Formato:   " + fmt.value("format_long_name").toString()
             + " (" + fmt.value("format_name").toString() + ")\n";
        const qint64 sz = fmt.value("size").toString().toLongLong();
        if (sz > 0) t += "Tamanho:   " + human(sz) + "\n";
        const double dur = fmt.value("duration").toString().toDouble();
        if (dur > 0) t += QStringLiteral("Duracao:   %1 s\n").arg(dur, 0, 'f', 3);
        const qint64 br = fmt.value("bit_rate").toString().toLongLong();
        if (br > 0) t += QStringLiteral("Bitrate:   %1 kb/s\n").arg(br / 1000);
        tagsOf(fmt, t);
    }

    const QJsonArray streams = root.value("streams").toArray();
    int vi = 0, ai = 0;
    for (const QJsonValue &sv : streams) {
        const QJsonObject s = sv.toObject();
        const QString ct = s.value("codec_type").toString();
        if (ct == "video") {
            t += QStringLiteral("\n=== VIDEO #%1 ===\n").arg(vi++);
            t += "Codec:     " + s.value("codec_long_name").toString()
                 + " (" + s.value("codec_name").toString() + ")\n";
            if (s.contains("profile")) t += "Profile:   " + s.value("profile").toVariant().toString() + "\n";
            t += QStringLiteral("Resolucao: %1 x %2\n").arg(s.value("width").toInt()).arg(s.value("height").toInt());
            if (s.contains("display_aspect_ratio")) t += "Aspeto:    " + s.value("display_aspect_ratio").toString() + "\n";
            t += "Pixel fmt: " + s.value("pix_fmt").toString() + "\n";
            if (s.contains("color_space"))
                t += "Cor:       " + s.value("color_space").toString() + " / "
                     + s.value("color_primaries").toString() + " / "
                     + s.value("color_transfer").toString() + "\n";
            t += "FPS:       " + fpsOf(s.value("r_frame_rate").toString()) + "\n";
            const qint64 br = s.value("bit_rate").toString().toLongLong();
            if (br > 0) t += QStringLiteral("Bitrate:   %1 kb/s\n").arg(br / 1000);
            if (s.contains("nb_frames")) t += "Frames:    " + s.value("nb_frames").toVariant().toString() + "\n";
            tagsOf(s, t);
        } else if (ct == "audio") {
            t += QStringLiteral("\n=== AUDIO #%1 ===\n").arg(ai++);
            t += "Codec:     " + s.value("codec_long_name").toString()
                 + " (" + s.value("codec_name").toString() + ")\n";
            t += "Sample:    " + s.value("sample_rate").toString() + " Hz\n";
            t += QStringLiteral("Canais:    %1 (%2)\n").arg(s.value("channels").toInt())
                     .arg(s.value("channel_layout").toString());
            if (s.contains("bits_per_raw_sample")) t += "Bits:      " + s.value("bits_per_raw_sample").toVariant().toString() + "\n";
            const qint64 br = s.value("bit_rate").toString().toLongLong();
            if (br > 0) t += QStringLiteral("Bitrate:   %1 kb/s\n").arg(br / 1000);
            tagsOf(s, t);
        } else if (!ct.isEmpty()) {
            t += QStringLiteral("\n=== %1 ===\n").arg(ct.toUpper());
            t += "Codec:     " + s.value("codec_name").toString() + "\n";
            tagsOf(s, t);
        }
    }

    return t;
}

void MainWindow::updateFileInfo(const QString &path)
{
    if (!m_infoText)
        return;
    if (path.isEmpty()) {
        m_infoText->setPlainText(QStringLiteral("Seleciona um ficheiro na lista para ver os metadados."));
        return;
    }
    const QString t = fileInfoText(path);
    m_infoText->setPlainText(t.isEmpty() ? QStringLiteral("Sem metadados.") : t);
}

void MainWindow::applyPreset(const QString &codec, const QString &qual)
{
    const int ci = m_codecCombo->findData(codec);
    if (ci >= 0)
        m_codecCombo->setCurrentIndex(ci);   // dispara onCodecChanged (codec + audio)
    const CodecInfo *info = Codecs::find(codec);
    if (info && info->honorsQuality) {
        const int qi = m_qualCombo->findData(qual);
        if (qi >= 0)
            m_qualCombo->setCurrentIndex(qi);
    }
    statusBar()->showMessage(QStringLiteral("Preset aplicado: %1").arg(info ? info->name : codec));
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
    // DXV com alpha nao e encodavel pelo FFmpeg -> hand-off para o Resolume Alley.
    if (m_codecCombo->currentData().toString() == QLatin1String("dxv_alpha")) {
        handoffToAlley();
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

void MainWindow::handoffToAlley()
{
    // Reune os caminhos de entrada da fila.
    QStringList inputs;
    for (int r = 0; r < m_queue->count(); ++r) {
        const QString p = m_queue->index(r, 0).data(Queue::PathRole).toString();
        if (!p.isEmpty())
            inputs << QDir::toNativeSeparators(p);
    }
    if (inputs.isEmpty()) {
        m_log->appendPlainText(QStringLiteral("! Sem ficheiros para abrir no Alley."));
        return;
    }

    QString alley = Tools::alley(Settings::instance().alleyPath());
    if (alley.isEmpty()) {
        const auto btn = QMessageBox::question(
            this, QStringLiteral("Resolume Alley nao encontrado"),
            QStringLiteral("O Resolume Alley e preciso para DXV com alpha e nao foi "
                           "encontrado.\n\nQueres indicar o Alley.exe manualmente?"),
            QMessageBox::Yes | QMessageBox::No);
        if (btn != QMessageBox::Yes)
            return;
        const QString picked = QFileDialog::getOpenFileName(
            this, QStringLiteral("Localizar Alley.exe"), QStringLiteral("C:/Program Files"),
            QStringLiteral("Alley (Alley.exe);;Executaveis (*.exe)"));
        if (picked.isEmpty())
            return;
        Settings::instance().setAlleyPath(picked);
        alley = QDir::toNativeSeparators(picked);
    }

    if (!QProcess::startDetached(alley, inputs))
        QProcess::startDetached(alley, {});   // fallback: abre sem argumentos

    m_log->clear();
    m_log->appendPlainText(QStringLiteral("== DXV Alpha: hand-off para o Resolume Alley =="));
    m_log->appendPlainText(QStringLiteral("Alley: %1").arg(alley));
    m_log->appendPlainText(QStringLiteral("Ficheiros (%1):").arg(inputs.size()));
    for (const QString &p : inputs)
        m_log->appendPlainText("  " + p);
    m_log->appendPlainText(QString());
    m_log->appendPlainText(QStringLiteral(
        "No Alley: se os ficheiros nao aparecerem automaticamente, arrasta-os para a "
        "janela. Depois escolhe uma opcao 'With Alpha' (DXV) e carrega em Convert."));
    statusBar()->showMessage(QStringLiteral("Aberto no Resolume Alley para DXV com alpha."));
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
