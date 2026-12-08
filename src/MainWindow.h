#pragma once

#include <QMainWindow>

class QTableView;
class QLineEdit;
class QComboBox;
class QLabel;
class QProgressBar;
class QPushButton;
class QPlainTextEdit;
class Queue;

// Janela principal do Smart Encoder (layout tipo Adobe Media Encoder).
class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);

    void enqueue(const QStringList &paths);   // abrir ficheiros/pastas por argumento
    void requestStart();                      // iniciar conversao programaticamente

protected:
    void dragEnterEvent(QDragEnterEvent *e) override;
    void dropEvent(QDropEvent *e) override;
    void showEvent(QShowEvent *e) override;

private:
    QWidget *buildHeader();
    QWidget *buildQueuePanel();
    QWidget *buildSettingsPanel();
    QWidget *buildActionsBar();
    QWidget *buildLogPanel();

    void addPaths(const QStringList &paths);
    void chooseOutput();
    void refreshFfmpegStatus();
    void refreshNotchStatus();
    void refreshCount();
    void updateEstimate();
    void onCodecChanged();
    void startConvert();
    void cancelConvert();
    void setRunning(bool running);
    void loadSettings();

    Queue *m_queue = nullptr;
    QTableView *m_table = nullptr;

    QLineEdit *m_outEdit = nullptr;
    QComboBox *m_codecCombo = nullptr;
    QComboBox *m_qualCombo = nullptr;
    QComboBox *m_srCombo = nullptr;
    QComboBox *m_bdCombo = nullptr;
    QComboBox *m_audioModeCombo = nullptr;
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
};
