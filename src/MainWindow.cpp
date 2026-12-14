#include "MainWindow.h"

#include <QAbstractItemView>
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
#include <QKeySequence>
#include <QScrollArea>
#include <QShortcut>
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
#include "core/AutoUpdater.h"
#include <QDesktopServices>
#include <QTimer>
#include "core/SysMonitor.h"
#include "core/Tools.h"
#include "ui/CollapsibleSection.h"
#include "ui/EditorTab.h"
#include "ui/PlayerTab.h"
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

// Cores usadas em texto rico (links/estado) — iguais as do theme.qss.
const char *const kAccent = "#38b6f5";   // ciano-azul do logotipo
const char *const kMuted = "#8fa2b8";
const char *const kOk = "#34d399";
const char *const kWarn = "#fbbf24";

QFrame *footerSep()
{
    auto *s = new QFrame;
    s->setObjectName(QStringLiteral("footerSep"));
    s->setFixedSize(1, 14);
    return s;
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
    m_tabs = tabs;
    tabs->setObjectName(QStringLiteral("tabs"));
    tabs->setDocumentMode(true);
    tabs->addTab(buildConvertTab(), QStringLiteral("CONVERTER"));
    m_editor = new EditorTab(m_queue);
    tabs->addTab(m_editor, QStringLiteral("EDITOR"));
    m_player = new PlayerTab(m_queue);
    tabs->addTab(m_player, QStringLiteral("PLAYER"));
    tabs->addTab(buildDownloadTab(), QStringLiteral("DOWNLOAD"));

    // Duplo clique num item da fila -> abre-o no editor.
    connect(m_table, &QTableView::doubleClicked, this, [this](const QModelIndex &idx) {
        if (!idx.isValid() || !m_queue->isEditable(idx.row()))
            return;
        m_editor->openRow(idx.row());
        m_tabs->setCurrentWidget(m_editor);
    });
    connect(m_queue, &Queue::editChanged, this, [this](int) { updateEstimate(); });

    // Corpo: separadores a esquerda + barra lateral de definicoes a direita
    // (a altura toda, redimensionavel e recolhivel — estilo Media Encoder).
    m_mainSplit = new QSplitter(Qt::Horizontal);
    m_mainSplit->setObjectName(QStringLiteral("mainSplit"));
    m_mainSplit->setChildrenCollapsible(false);
    m_mainSplit->setHandleWidth(1);
    m_mainSplit->addWidget(tabs);
    m_mainSplit->addWidget(buildSidebar());
    m_mainSplit->setStretchFactor(0, 1);
    m_mainSplit->setStretchFactor(1, 0);
    const int sw = qBound(360, Settings::instance().sidebarWidth(), 560);
    m_mainSplit->setSizes({width() - sw, sw});
    connect(m_mainSplit, &QSplitter::splitterMoved, this, [this] {
        if (m_sidebar && m_sidebar->isVisible())
            Settings::instance().setSidebarWidth(m_sidebar->width());
    });
    root->addWidget(m_mainSplit, 1);

    setCentralWidget(central);
    buildFooter();
    setSidebarVisible(Settings::instance().sidebarVisible());

    // Ctrl+. abre/fecha a barra lateral.
    auto *sc = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_Period), this);
    connect(sc, &QShortcut::activated, this,
            [this] { setSidebarVisible(!(m_sidebar && m_sidebar->isVisible())); });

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
                        QStringLiteral("== Download concluido: %1 ficheiro(s); %2 adicionado(s) à fila ==")
                            .arg(files.size()).arg(added));
                    if (added > 0) {
                        refreshCount();
                        statusBar()->showMessage(
                            QStringLiteral("%1 ficheiro(s) adicionados à fila de conversão.").arg(added));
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

        // Verificacao da ultima versao no GitHub (estado visivel no rodape).
        QTimer::singleShot(1500, this, [this] { runUpdateCheck(); });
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
            QStringLiteral("SMART<span style='color:%1'>ENCODER</span>").arg(QLatin1String(kAccent)));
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

    // Abre/fecha a barra lateral de definicoes (Ctrl+.).
    m_sidebarBtn = new QPushButton(QStringLiteral("DEFINIÇÕES"));
    m_sidebarBtn->setObjectName(QStringLiteral("sidebarBtn"));
    m_sidebarBtn->setCheckable(true);
    m_sidebarBtn->setCursor(Qt::PointingHandCursor);
    m_sidebarBtn->setToolTip(QStringLiteral("Mostrar / esconder as definições de saída (Ctrl+.)"));
    connect(m_sidebarBtn, &QPushButton::toggled, this, [this](bool on) { setSidebarVisible(on); });
    lay->addWidget(m_sidebarBtn);

    return header;
}

QWidget *MainWindow::buildConvertTab()
{
    auto *bodyWrap = new QWidget;
    auto *bodyLay = new QVBoxLayout(bodyWrap);
    bodyLay->setContentsMargins(16, 16, 16, 12);
    bodyLay->setSpacing(12);

    // As definicoes vivem na barra lateral direita; aqui fica a fila a largura toda.
    bodyLay->addWidget(buildQueuePanel(), 1);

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
    m_dlFormatCombo->addItem(QStringLiteral("Vídeo + áudio (.mp4)"), "both");
    m_dlFormatCombo->addItem(QStringLiteral("Só áudio (.wav)"), "audio");
    m_dlFormatCombo->addItem(QStringLiteral("Só vídeo"), "video");
    row->addWidget(m_dlFormatCombo, 1);
    row->addWidget(new QLabel(QStringLiteral("Resolução")));
    m_dlResCombo = new QComboBox;
    m_dlResCombo->addItem(QStringLiteral("Máxima"), "max");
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
        "Os ficheiros descarregados são adicionados automaticamente à fila de conversão. "
        "Usa apenas para conteúdo a que tens direito, respeitando os termos de cada plataforma."));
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
        m_dlLog->appendPlainText(QStringLiteral("! yt-dlp não encontrado junto ao Smart Encoder."));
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
        m_dlLog->appendPlainText(QStringLiteral("! yt-dlp não encontrado."));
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
    m_addBtn = new QPushButton(QStringLiteral("+  VÍDEOS"));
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

    auto *hint = new QLabel(QStringLiteral("Arrasta vídeos ou pastas para aqui"));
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
            this, QStringLiteral("Adicionar vídeos ou sequências de imagens"), dir,
            QStringLiteral("Media (%1 %2);;Vídeos (%1);;Sequências de imagens (%2);;Todos (*.*)")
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
    panel->setObjectName(QStringLiteral("sidebarPanel"));
    auto *lay = new QVBoxLayout(panel);
    lay->setContentsMargins(16, 12, 16, 16);
    lay->setSpacing(10);

    // --- PRESETS (chips rapidos) ---
    lay->addWidget(sectionLabel(QStringLiteral("PRESETS")));
    // Grelha 3 colunas: os chips nunca forcam a barra lateral a alargar.
    auto *presetRow = new QGridLayout;
    presetRow->setHorizontalSpacing(6);
    presetRow->setVerticalSpacing(6);
    int chipIdx = 0;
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
        chip->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        presetRow->addWidget(chip, chipIdx / 3, chipIdx % 3);
        ++chipIdx;
    }
    lay->addLayout(presetRow);

    // --- SAIDA ---
    lay->addSpacing(2);
    lay->addWidget(sectionLabel(QStringLiteral("PASTA DE SAÍDA")));
    auto *outRow = new QHBoxLayout;
    m_outEdit = new QLineEdit;
    m_outEdit->setPlaceholderText(QStringLiteral("Pasta de saída (criada automaticamente)"));
    auto *outBtn = new QPushButton(QStringLiteral("ESCOLHER"));
    outRow->addWidget(m_outEdit, 1);
    outRow->addWidget(outBtn);
    lay->addLayout(outRow);

    // --- Seccao VIDEO (recolhivel) ---
    auto *vidSec = new CollapsibleSection(QStringLiteral("VÍDEO"), true);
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
            "HAP, DXV, NotchLC e Sequência TIFF usam a sua qualidade nativa constante, "
            "por isso o seletor fica desativado nesses codecs. Em H.264/H.265/AV1/ProRes "
            "e ajustável."));
        g->addWidget(m_qualCombo, 1, 1);
        g->addWidget(new QLabel(QStringLiteral("FPS de saída")), 2, 0);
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
            "Frame rate de entrada para sequências de imagens (TIFF/PNG numerados)."));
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
    auto *audSec = new CollapsibleSection(QStringLiteral("ÁUDIO"), true);
    {
        auto *g = new QGridLayout;
        g->setHorizontalSpacing(10);
        g->setVerticalSpacing(8);
        g->addWidget(new QLabel(QStringLiteral("Modo")), 0, 0);
        m_audioModeCombo = new QComboBox;
        m_audioModeCombo->addItem(QStringLiteral("Embebido no vídeo"), "embed");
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
            "degrades cortados (ex.: vídeos sacados do LinkedIn)."));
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
    auto *depSec = new CollapsibleSection(QStringLiteral("DEPENDÊNCIAS"), false);
    {
        auto *dw = new QVBoxLayout;
        dw->setSpacing(6);
        m_ffmpegStatus = new QLabel;
        dw->addWidget(m_ffmpegStatus);
        m_notchStatus = new QLabel;
        m_notchStatus->setWordWrap(true);
        dw->addWidget(m_notchStatus);
        auto *hint = new QLabel(QStringLiteral(
            "Regra de ouro: HAP, DXV e NotchLC geram sempre vídeo + .wav separados. "
            "Nos outros codecs o áudio vai embebido por defeito (ou separado). "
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

    // As caixas de selecao nao alargam ao item mais comprido (ex. "DXV Alpha (via
    // Resolume Alley)"): ocupam a largura da barra lateral e o texto e abreviado.
    for (QComboBox *cb : panel->findChildren<QComboBox *>()) {
        cb->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        cb->setMinimumContentsLength(8);
        cb->setSizePolicy(QSizePolicy::Expanding, cb->sizePolicy().verticalPolicy());
        if (cb->view())
            cb->view()->setMinimumWidth(260);   // a lista aberta continua legivel
    }

    auto *scroll = new QScrollArea;
    scroll->setObjectName(QStringLiteral("settingsScroll"));
    scroll->setWidget(panel);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    return scroll;
}

QWidget *MainWindow::buildSidebar()
{
    auto *side = new QFrame;
    side->setObjectName(QStringLiteral("sidebar"));
    side->setMinimumWidth(360);
    side->setMaximumWidth(560);
    auto *lay = new QVBoxLayout(side);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(0);

    auto *head = new QFrame;
    head->setObjectName(QStringLiteral("sidebarHead"));
    auto *hl = new QHBoxLayout(head);
    hl->setContentsMargins(16, 10, 8, 10);
    hl->setSpacing(6);
    auto *title = new QLabel(QStringLiteral("DEFINIÇÕES DE SAÍDA"));
    title->setObjectName(QStringLiteral("sidebarTitle"));
    auto *closeBtn = new QPushButton(QStringLiteral("✕"));
    closeBtn->setObjectName(QStringLiteral("sidebarClose"));
    closeBtn->setCursor(Qt::PointingHandCursor);
    closeBtn->setToolTip(QStringLiteral("Esconder a barra lateral (Ctrl+.)"));
    connect(closeBtn, &QPushButton::clicked, this, [this] { setSidebarVisible(false); });
    hl->addWidget(title);
    hl->addStretch(1);
    hl->addWidget(closeBtn);

    lay->addWidget(head);
    lay->addWidget(buildSettingsPanel(), 1);

    m_sidebar = side;
    return side;
}

void MainWindow::setSidebarVisible(bool on)
{
    if (m_sidebar)
        m_sidebar->setVisible(on);
    if (m_sidebarBtn) {
        m_sidebarBtn->blockSignals(true);
        m_sidebarBtn->setChecked(on);
        m_sidebarBtn->setText(on ? QStringLiteral("DEFINIÇÕES  ›")
                                 : QStringLiteral("‹  DEFINIÇÕES"));
        m_sidebarBtn->blockSignals(false);
    }
    Settings::instance().setSidebarVisible(on);
}

void MainWindow::buildFooter()
{
    QStatusBar *sb = statusBar();
    sb->setSizeGripEnabled(false);
    sb->showMessage(QStringLiteral("Pronto."));

    // Versao + estado da atualizacao (clicavel: verificar / descarregar).
    m_versionLabel = new QLabel;
    m_versionLabel->setObjectName(QStringLiteral("versionLabel"));
    m_versionLabel->setTextFormat(Qt::RichText);
    m_versionLabel->setTextInteractionFlags(Qt::LinksAccessibleByMouse);
    m_versionLabel->setOpenExternalLinks(false);
    connect(m_versionLabel, &QLabel::linkActivated, this, [this](const QString &href) {
        if (href == QLatin1String("check"))
            runUpdateCheck();
        else if (href == QLatin1String("installnow"))
            installUpdateNow();
        else if (href == QLatin1String("postpone"))
            postponeUpdate();
        else if (href == QLatin1String("openupdate"))
            QDesktopServices::openUrl(QUrl::fromLocalFile(AutoUpdater::downloadDir()));
        else
            QDesktopServices::openUrl(QUrl(href));
    });
    setVersionState(QStringLiteral("<span style='color:%1'>a verificar atualizações…</span>")
                        .arg(QLatin1String(kMuted)));

    auto *copy = new QLabel(QStringLiteral("Copyright – All rights reserved © 2026 – N.G.T."));
    copy->setObjectName(QStringLiteral("copyLabel"));

    // Monitor de CPU / RAM / GPU.
    m_sysLabel = new QLabel(QStringLiteral("CPU —  ·  RAM —  ·  GPU —"));
    m_sysLabel->setObjectName(QStringLiteral("sysLabel"));

    sb->addPermanentWidget(m_versionLabel);
    sb->addPermanentWidget(footerSep());
    sb->addPermanentWidget(copy);
    sb->addPermanentWidget(footerSep());
    sb->addPermanentWidget(m_sysLabel);

    m_sysMon = new SysMonitor(this);
    connect(m_sysMon, &SysMonitor::sample, this, [this](int cpu, int ram, int gpu) {
        m_sysLabel->setText(QStringLiteral("CPU %1%  ·  RAM %2%  ·  GPU %3")
                                .arg(cpu).arg(ram)
                                .arg(gpu < 0 ? QStringLiteral("—") : QStringLiteral("%1%").arg(gpu)));
    });
    m_sysMon->start(1500);
}

void MainWindow::setVersionState(const QString &html)
{
    if (!m_versionLabel)
        return;
    m_versionLabel->setText(QStringLiteral("SMART ENCODER v%1&nbsp;&nbsp;·&nbsp;&nbsp;%2")
                                .arg(QApplication::applicationVersion(), html));
}

void MainWindow::runUpdateCheck()
{
    if (m_updateChecking)
        return;
    if (!m_updater) {
        m_updater = new UpdateChecker(this);
        connect(m_updater, &UpdateChecker::updateAvailable, this,
                [this](const QString &ver, const QString &url) {
                    m_updateChecking = false;
                    if (startAutoUpdate(ver, url))
                        return;   // descarga + instalacao automaticas
                    setVersionState(
                        QStringLiteral("<a href=\"%1\" style=\"color:%2;text-decoration:none;\">"
                                       "<b>⬆ nova versão v%3 — descarregar</b></a>")
                            .arg(url, QLatin1String(kAccent), ver));
                    if (m_updateLabel) {
                        m_updateLabel->setText(
                            QStringLiteral("<a href=\"%1\" style=\"color:%2;text-decoration:none;\">"
                                           "⬆ Nova versão v%3 — descarregar</a>")
                                .arg(url, QLatin1String(kAccent), ver));
                        m_updateLabel->setVisible(true);
                    }
                    statusBar()->showMessage(
                        QStringLiteral("Nova versão v%1 disponível no GitHub.").arg(ver), 8000);
                });
        connect(m_updater, &UpdateChecker::upToDate, this, [this](const QString &) {
            m_updateChecking = false;
            if (m_updateLabel)
                m_updateLabel->setVisible(false);
            setVersionState(QStringLiteral("<span style='color:%1'>✓ atualizado</span>"
                                           "&nbsp;&nbsp;<a href='check' style='color:%2;"
                                           "text-decoration:none;'>verificar</a>")
                                .arg(QLatin1String(kOk), QLatin1String(kMuted)));
        });
        connect(m_updater, &UpdateChecker::checkFailed, this, [this] {
            m_updateChecking = false;
            setVersionState(QStringLiteral("<span style='color:%1'>sem ligação ao GitHub</span>"
                                           "&nbsp;&nbsp;<a href='check' style='color:%2;"
                                           "text-decoration:none;'>tentar de novo</a>")
                                .arg(QLatin1String(kWarn), QLatin1String(kMuted)));
        });
    }
    m_updateChecking = true;
    setVersionState(QStringLiteral("<span style='color:%1'>a verificar atualizações…</span>")
                        .arg(QLatin1String(kMuted)));
    // SMARTENCODER_FAKE_VERSION: finge uma versao antiga (testes da atualizacao).
    const QString fake = qEnvironmentVariable("SMARTENCODER_FAKE_VERSION");
    m_updater->check(fake.isEmpty() ? QApplication::applicationVersion() : fake);
}

// ---------------------------------------------------------------- atualizacao automatica

bool MainWindow::startAutoUpdate(const QString &ver, const QString &url)
{
    if (!m_autoUpdateEnabled || !Settings::instance().autoUpdate())
        return false;
    const bool installed = AutoUpdater::isInstalledCopy();
    const ReleaseAsset asset = installed ? m_updater->installer() : m_updater->portable();
    if (!asset.isValid())
        return false;
    if (m_autoUpd && m_autoUpd->isBusy())
        return true;

    m_updVersion = ver;
    m_updUrl = url;
    if (!m_autoUpd) {
        m_autoUpd = new AutoUpdater(this);
        connect(m_autoUpd, &AutoUpdater::progress, this, [this](int pct) {
            if (pct < 100)
                setVersionState(QStringLiteral("<span style='color:%1'><b>⬆ v%2</b> — a descarregar "
                                               "%3%</span>")
                                    .arg(QLatin1String(kAccent), m_updVersion).arg(pct));
        });
        connect(m_autoUpd, &AutoUpdater::failed, this, [this](const QString &why) {
            m_log->appendPlainText(QStringLiteral("! Atualização automática: %1").arg(why));
            setVersionState(QStringLiteral("<a href=\"%1\" style=\"color:%2;text-decoration:none;\">"
                                           "<b>⬆ nova versão v%3 — descarregar</b></a>")
                                .arg(m_updUrl, QLatin1String(kAccent), m_updVersion));
        });
        connect(m_autoUpd, &AutoUpdater::ready, this, [this](const QString &file) {
            if (!AutoUpdater::isInstalledCopy()) {
                // Portatil: nao se pode substituir a si propria enquanto esta aberta.
                setVersionState(QStringLiteral("<span style='color:%1'><b>⬆ v%2 descarregada</b></span>"
                                               "&nbsp;&nbsp;<a href='openupdate' style='color:%3;"
                                               "text-decoration:none;'>abrir pasta</a>")
                                    .arg(QLatin1String(kOk), m_updVersion, QLatin1String(kAccent)));
                statusBar()->showMessage(
                    QStringLiteral("Nova versão portátil v%1 guardada em %2").arg(m_updVersion, file), 15000);
                return;
            }
            m_updCountdown = 10;
            if (!m_updTimer) {
                m_updTimer = new QTimer(this);
                m_updTimer->setInterval(1000);
                connect(m_updTimer, &QTimer::timeout, this, &MainWindow::updateTick);
            }
            m_updTimer->start();
            updateTick();
        });
    }
    if (m_updateLabel)
        m_updateLabel->setVisible(false);
    m_autoUpd->download(asset);
    return true;
}

void MainWindow::updateTick()
{
    // Nunca interrompe trabalho: espera que a conversao / o download terminem.
    if (isConverting() || isDownloading()) {
        m_updCountdown = 10;
        setVersionState(QStringLiteral("<span style='color:%1'><b>⬆ v%2 pronta</b> — instala "
                                       "quando o trabalho em curso terminar</span>")
                            .arg(QLatin1String(kAccent), m_updVersion));
        return;
    }
    if (m_updCountdown <= 0) {
        installUpdateNow();
        return;
    }
    setVersionState(QStringLiteral("<span style='color:%1'><b>⬆ a instalar v%2 em %3 s</b></span>"
                                   "&nbsp;&nbsp;<a href='installnow' style='color:%4;"
                                   "text-decoration:none;'>agora</a>&nbsp;·&nbsp;"
                                   "<a href='postpone' style='color:%5;text-decoration:none;'>adiar</a>")
                        .arg(QLatin1String(kAccent), m_updVersion)
                        .arg(m_updCountdown)
                        .arg(QLatin1String(kAccent), QLatin1String(kMuted)));
    if (m_updCountdown == 10)
        statusBar()->showMessage(QStringLiteral("Nova versão v%1 descarregada e verificada: o Smart "
                                                "Encoder vai fechar, instalar e abrir de novo.")
                                     .arg(m_updVersion), 10000);
    --m_updCountdown;
}

void MainWindow::postponeUpdate()
{
    if (m_updTimer)
        m_updTimer->stop();
    setVersionState(QStringLiteral("<span style='color:%1'><b>⬆ v%2 pronta</b></span>"
                                   "&nbsp;&nbsp;<a href='installnow' style='color:%3;"
                                   "text-decoration:none;'>instalar agora</a>")
                        .arg(QLatin1String(kAccent), m_updVersion, QLatin1String(kAccent)));
}

void MainWindow::installUpdateNow()
{
    if (m_updTimer)
        m_updTimer->stop();
    if (!m_autoUpd || m_autoUpd->readyFile().isEmpty())
        return;
    if (isConverting() || isDownloading()) {   // "agora" a meio de trabalho: espera
        m_updCountdown = 0;
        m_updTimer->start();
        return;
    }
    setVersionState(QStringLiteral("<span style='color:%1'><b>⬆ a instalar v%2…</b></span>")
                        .arg(QLatin1String(kAccent), m_updVersion));
    QString err;
    if (!m_autoUpd->launchInstaller(&err)) {
        m_log->appendPlainText(QStringLiteral("! Atualização: %1").arg(err));
        setVersionState(QStringLiteral("<span style='color:%1'>%2</span>&nbsp;&nbsp;"
                                       "<a href='installnow' style='color:%3;text-decoration:none;'>"
                                       "tentar de novo</a>")
                            .arg(QLatin1String(kWarn), err.toHtmlEscaped(), QLatin1String(kAccent)));
        return;
    }
    if (qEnvironmentVariableIsSet("SMARTENCODER_UPDATE_DRYRUN")) {
        setVersionState(QStringLiteral("<span style='color:%1'>dry-run: instalador pronto</span>")
                            .arg(QLatin1String(kOk)));
        return;
    }
    // O instalador fecha o que restar, instala e volta a abrir o Smart Encoder.
    QTimer::singleShot(300, qApp, &QApplication::quit);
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
        QStringLiteral("Estimativa: áudio ~%1 MB  ·  vídeo ~%2 MB  (total ~%3 MB)")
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
        m_ffmpegStatus->setText(QStringLiteral("✖  FFmpeg não encontrado"));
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

bool MainWindow::isConverting() const
{
    return m_queue->isRunning();
}

void MainWindow::requestDownload(const QString &url)
{
    m_urlEdit->setPlainText(url);
    startDownload();
}

bool MainWindow::isDownloading() const
{
    return m_dlCancelBtn && m_dlCancelBtn->isEnabled();
}

QString MainWindow::downloadLog() const
{
    return m_dlLog ? m_dlLog->toPlainText() : QString();
}

void MainWindow::playFile(const QString &path)
{
    m_tabs->setCurrentWidget(m_player);
    m_player->openFile(path);
}

void MainWindow::playerScreenshot(const QString &png)
{
    m_player->screenshotTo(png);
    // Captura da janela + area do video (o mpv desenha na GPU e nao aparece no grab):
    // permite compor a imagem final com o frame real do mpv (documentacao/site).
    grab().save(png + QStringLiteral(".window.png"));
    const QRect r = m_player->videoRectIn(this);
    QFile f(png + QStringLiteral(".rect.txt"));
    if (f.open(QIODevice::WriteOnly | QIODevice::Text))
        f.write(QStringLiteral("%1 %2 %3 %4 %5").arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height())
                    .arg(devicePixelRatioF()).toUtf8());
}

QString MainWindow::playerStatus() const
{
    return m_player->statusText();
}

void MainWindow::showTab(const QString &name)
{
    for (int i = 0; i < m_tabs->count(); ++i)
        if (m_tabs->tabText(i).compare(name, Qt::CaseInsensitive) == 0)
            m_tabs->setCurrentIndex(i);
}

void MainWindow::applyEditSpec(const QString &spec)
{
    // "in:out[:a-b,c-d]"  (segundos; out vazio ou -1 = ate ao fim)
    const QStringList p = spec.split(QLatin1Char(':'));
    EditList e;
    if (p.size() > 0 && !p.at(0).isEmpty())
        e.in = p.at(0).toDouble();
    if (p.size() > 1 && !p.at(1).isEmpty())
        e.out = p.at(1).toDouble();
    if (p.size() > 2)
        for (const QString &c : p.at(2).split(QLatin1Char(','), Qt::SkipEmptyParts)) {
            const QStringList ab = c.split(QLatin1Char('-'));
            if (ab.size() == 2)
                e.cuts.append({ab.at(0).toDouble(), ab.at(1).toDouble()});
        }
    for (int r = 0; r < m_queue->count(); ++r)
        m_queue->setEdit(r, e);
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
        return QStringLiteral("ffprobe não encontrado.");
    QProcess p;
#ifdef Q_OS_WIN
    p.setCreateProcessArgumentsModifier(
        [](QProcess::CreateProcessArguments *a) { a->flags |= 0x08000000; });
#endif
    p.start(ffprobe, {"-v", "quiet", "-print_format", "json",
                      "-show_format", "-show_streams", path});
    if (!p.waitForStarted(3000) || !p.waitForFinished(15000))
        return QStringLiteral("Não foi possível ler os metadados.");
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
        if (dur > 0) t += QStringLiteral("Duração:   %1 s\n").arg(dur, 0, 'f', 3);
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
            t += QStringLiteral("\n=== VÍDEO #%1 ===\n").arg(vi++);
            t += "Codec:     " + s.value("codec_long_name").toString()
                 + " (" + s.value("codec_name").toString() + ")\n";
            if (s.contains("profile")) t += "Profile:   " + s.value("profile").toVariant().toString() + "\n";
            t += QStringLiteral("Resolução: %1 x %2\n").arg(s.value("width").toInt()).arg(s.value("height").toInt());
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
            t += QStringLiteral("\n=== ÁUDIO #%1 ===\n").arg(ai++);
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
        this, QStringLiteral("Pasta de saída"), m_outEdit->text());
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
        m_log->appendPlainText(QStringLiteral("! FFmpeg não encontrado. Instala-o ou coloca-o em deps\\."));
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
            this, QStringLiteral("Resolume Alley não encontrado"),
            QStringLiteral("O Resolume Alley é preciso para DXV com alpha e não foi "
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
        "No Alley: se os ficheiros não aparecerem automaticamente, arrasta-os para a "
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
    if (paths.isEmpty())
        return;
    // No separador PLAYER, largar um ficheiro abre-o no player (nao vai para a fila).
    if (m_tabs->currentWidget() == m_player && QFileInfo(paths.first()).isFile()) {
        m_player->openFile(paths.first());
        return;
    }
    addPaths(paths);
}
