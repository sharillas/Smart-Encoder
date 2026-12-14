#pragma once

#include <QMainWindow>

class QTableView;
class QLineEdit;
class QComboBox;
class QLabel;
class QProgressBar;
class QPushButton;
class QCheckBox;
class QPlainTextEdit;
class QSplitter;
class Queue;
class Downloader;
class SysMonitor;
class UpdateChecker;
class QTabWidget;
class EditorTab;
class PlayerTab;
class AutoUpdater;
class QTimer;

// Janela principal do Smart Encoder (layout tipo Adobe Media Encoder).
class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);

    void enqueue(const QStringList &paths);   // abrir ficheiros/pastas por argumento
    void requestStart();                      // iniciar conversao programaticamente
    void showTab(const QString &name);        // "editor", "player", ... (linha de comandos)
    void applyEditSpec(const QString &spec);  // "in:out[:a-b,c-d]" em todos os itens (testes)
    bool isConverting() const;
    void setAutoUpdateEnabled(bool on) { m_autoUpdateEnabled = on; }   // modos de teste
    void requestDownload(const QString &url); // separador DOWNLOAD (testes)
    bool isDownloading() const;
    QString downloadLog() const;
    void playFile(const QString &path);       // separador PLAYER (testes)
    void playerScreenshot(const QString &png);
    QString playerStatus() const;

protected:
    void dragEnterEvent(QDragEnterEvent *e) override;
    void dropEvent(QDropEvent *e) override;
    void showEvent(QShowEvent *e) override;

private:
    QWidget *buildHeader();
    QWidget *buildConvertTab();
    QWidget *buildDownloadTab();
    QWidget *buildQueuePanel();
    QWidget *buildSettingsPanel();      // conteudo das definicoes (presets/saida/video/...)
    QWidget *buildSidebar();            // barra lateral direita que contem as definicoes
    QWidget *buildActionsBar();
    QWidget *buildLogPanel();
    void buildFooter();                 // rodape: versao/atualizacao, copyright, CPU/RAM/GPU

    void setSidebarVisible(bool on);    // mostra/esconde a barra lateral (guardado)
    void runUpdateCheck();              // verifica a ultima versao no GitHub
    bool startAutoUpdate(const QString &ver, const QString &url);  // descarga automatica
    void updateTick();                  // contagem decrescente / espera por trabalho em curso
    void postponeUpdate();
    void installUpdateNow();
    void setVersionState(const QString &html);

    void startDownload();
    void chooseDownloadDir();

    void addPaths(const QStringList &paths);
    QString fileInfoText(const QString &path);  // metadados (ffprobe) formatados
    void updateFileInfo(const QString &path);   // atualiza a seccao INFO DO FICHEIRO
    void applyPreset(const QString &codec, const QString &qual);
    void chooseOutput();
    void refreshFfmpegStatus();
    void refreshNotchStatus();
    void refreshCount();
    void updateEstimate();
    void onCodecChanged();
    void startConvert();
    void handoffToAlley();   // DXV com alpha -> abre os ficheiros no Resolume Alley
    void cancelConvert();
    void setRunning(bool running);
    void loadSettings();

    Queue *m_queue = nullptr;
    QTableView *m_table = nullptr;
    QTabWidget *m_tabs = nullptr;
    EditorTab *m_editor = nullptr;
    PlayerTab *m_player = nullptr;
    UpdateChecker *m_updater = nullptr;
    QLabel *m_updateLabel = nullptr;        // aviso de nova versao (header)
    QLabel *m_versionLabel = nullptr;       // rodape: versao + estado da atualizacao
    bool m_updateChecking = false;
    AutoUpdater *m_autoUpd = nullptr;       // descarga + instalacao automaticas
    QTimer *m_updTimer = nullptr;
    QString m_updVersion, m_updUrl;
    int m_updCountdown = 10;
    bool m_autoUpdateEnabled = true;        // desligado nos modos de teste

    QSplitter *m_mainSplit = nullptr;       // [separadores | barra lateral]
    QWidget *m_sidebar = nullptr;           // barra lateral de definicoes
    QPushButton *m_sidebarBtn = nullptr;    // botao no cabecalho que abre/fecha a barra

    QLineEdit *m_outEdit = nullptr;
    QComboBox *m_codecCombo = nullptr;
    QComboBox *m_qualCombo = nullptr;
    QComboBox *m_srCombo = nullptr;
    QComboBox *m_bdCombo = nullptr;
    QComboBox *m_audioModeCombo = nullptr;
    QComboBox *m_fpsCombo = nullptr;
    QComboBox *m_importFpsCombo = nullptr;  // FPS de entrada para sequencias
    QComboBox *m_bitsCombo = nullptr;       // COR: profundidade
    QComboBox *m_rangeCombo = nullptr;      // COR: gama (range)
    QComboBox *m_cspaceCombo = nullptr;     // COR: espaco de cor
    QCheckBox *m_debandCheck = nullptr;     // COR: reduzir banding
    QPlainTextEdit *m_infoText = nullptr;   // INFO DO FICHEIRO (ffprobe)
    QLabel *m_estLabel = nullptr;
    QLabel *m_ffmpegStatus = nullptr;
    QLabel *m_notchStatus = nullptr;
    QLabel *m_countLabel = nullptr;

    QProgressBar *m_overall = nullptr;
    QPushButton *m_convertBtn = nullptr;
    QPushButton *m_cancelBtn = nullptr;
    QPushButton *m_addBtn = nullptr;
    QPushButton *m_folderBtn = nullptr;
    QPushButton *m_clearBtn = nullptr;

    QPlainTextEdit *m_log = nullptr;

    // Separador Download (yt-dlp)
    Downloader *m_downloader = nullptr;
    QPlainTextEdit *m_urlEdit = nullptr;
    QComboBox *m_dlFormatCombo = nullptr;
    QComboBox *m_dlResCombo = nullptr;
    QLineEdit *m_dlOutEdit = nullptr;
    QPushButton *m_dlBtn = nullptr;
    QPushButton *m_dlCancelBtn = nullptr;
    QPushButton *m_dlClearBtn = nullptr;
    QProgressBar *m_dlProgress = nullptr;
    QPlainTextEdit *m_dlLog = nullptr;

    // Monitor de sistema (footer)
    SysMonitor *m_sysMon = nullptr;
    QLabel *m_sysLabel = nullptr;
};
