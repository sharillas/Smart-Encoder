// Smart Encoder - ponto de entrada (C++/Qt).
#include <QApplication>
#include <QFile>
#include <QFont>
#include <QStringList>
#include <QTimer>

#include "MainWindow.h"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setApplicationName("Smart Encoder");
    app.setOrganizationName("Smart");
#ifdef SE_VERSION
    app.setApplicationVersion(QStringLiteral(SE_VERSION));
#else
    app.setApplicationVersion(QStringLiteral("0.0.0"));
#endif

    QFont base("Segoe UI", 10);
    app.setFont(base);

    // Tema (QSS) embebido nos recursos.
    QFile qss(QStringLiteral(":/theme.qss"));
    if (qss.open(QIODevice::ReadOnly | QIODevice::Text)) {
        app.setStyleSheet(QString::fromUtf8(qss.readAll()));
        qss.close();
    }

    // Argumentos: ficheiros/pastas a adicionar; --run inicia a conversao.
    // --snapshot <ficheiro.png>: grava uma imagem da propria janela e sai
    // (usado para rever o design; combinar com QT_QPA_PLATFORM=offscreen).
    // --tab <converter|editor|player|download>: separador inicial.
    // --edit <in:out[:a-b,c-d...]>: aplica uma edicao a todos os itens (testes).
    QStringList files;
    bool run = false, quitWhenDone = false;
    QString snapshot, tab, edit, download, dllog, play, playshot, winSize;
    int snapDelay = 4500;
    const QStringList args = app.arguments();
    for (int i = 1; i < args.size(); ++i) {
        if (args.at(i) == QStringLiteral("--run"))
            run = true;
        else if (args.at(i) == QStringLiteral("--quit"))
            quitWhenDone = true;
        else if (args.at(i) == QStringLiteral("--snapshot") && i + 1 < args.size())
            snapshot = args.at(++i);
        else if (args.at(i) == QStringLiteral("--tab") && i + 1 < args.size())
            tab = args.at(++i);
        else if (args.at(i) == QStringLiteral("--edit") && i + 1 < args.size())
            edit = args.at(++i);
        else if (args.at(i) == QStringLiteral("--download") && i + 1 < args.size())
            download = args.at(++i);
        else if (args.at(i) == QStringLiteral("--dllog") && i + 1 < args.size())
            dllog = args.at(++i);
        else if (args.at(i) == QStringLiteral("--play") && i + 1 < args.size())
            play = args.at(++i);
        else if (args.at(i) == QStringLiteral("--playshot") && i + 1 < args.size())
            playshot = args.at(++i);
        else if (args.at(i) == QStringLiteral("--size") && i + 1 < args.size())
            winSize = args.at(++i);   // ex.: 1440x900 (capturas)
        else if (args.at(i) == QStringLiteral("--snapdelay") && i + 1 < args.size())
            snapDelay = args.at(++i).toInt();
        else
            files << args.at(i);
    }

    MainWindow window;
    // Nos modos de teste/automacao nao instalar atualizacoes sozinho (so com dry-run).
    const bool testMode = run || !snapshot.isEmpty() || !download.isEmpty() || !play.isEmpty()
                          || !edit.isEmpty();
    if (testMode && !qEnvironmentVariableIsSet("SMARTENCODER_UPDATE_DRYRUN"))
        window.setAutoUpdateEnabled(false);
    if (!winSize.isEmpty()) {
        const QStringList wh = winSize.split(QLatin1Char('x'));
        if (wh.size() == 2)
            window.resize(wh.at(0).toInt(), wh.at(1).toInt());
    }
    window.show();

    if (!files.isEmpty())
        window.enqueue(files);
    if (!edit.isEmpty())
        window.applyEditSpec(edit);
    if (!tab.isEmpty())
        window.showTab(tab);
    if (run)
        QTimer::singleShot(600, &window, [&window] { window.requestStart(); });
    if (run && quitWhenDone) {
        // --quit: sai quando a fila terminar (testes automaticos).
        auto *poll = new QTimer(&window);
        QObject::connect(poll, &QTimer::timeout, &window, [&window] {
            if (!window.isConverting())
                QApplication::quit();
        });
        QTimer::singleShot(2000, poll, [poll] { poll->start(500); });
    }
    if (!download.isEmpty()) {
        // --download <url> [--dllog f]: corre o separador DOWNLOAD (testes); sai no fim
        // e grava o log do separador em f.
        QTimer::singleShot(600, &window, [&window, download] {
            window.showTab(QStringLiteral("download"));
            window.requestDownload(download);
        });
        auto *poll = new QTimer(&window);
        QObject::connect(poll, &QTimer::timeout, &window, [&window, dllog] {
            if (window.isDownloading())
                return;
            if (!dllog.isEmpty()) {
                QFile f(dllog);
                if (f.open(QIODevice::WriteOnly | QIODevice::Text))
                    f.write(window.downloadLog().toUtf8());
            }
            QApplication::quit();
        });
        QTimer::singleShot(2500, poll, [poll] { poll->start(500); });
    }
    if (!play.isEmpty()) {
        // --play <ficheiro> [--playshot f.png]: abre no PLAYER, grava o que o mpv
        // desenha (screenshot "window" do mpv) + estado em f.png.txt e sai (testes).
        QTimer::singleShot(500, &window, [&window, play] { window.playFile(play); });
        QTimer::singleShot(6000, &window, [&window, playshot] {
            if (!playshot.isEmpty())
                window.playerScreenshot(playshot);
        });
        QTimer::singleShot(8000, &window, [&window, playshot] {
            if (!playshot.isEmpty()) {
                QFile f(playshot + QStringLiteral(".txt"));
                if (f.open(QIODevice::WriteOnly | QIODevice::Text))
                    f.write(window.playerStatus().toUtf8());
            }
            QApplication::quit();
        });
    }
    if (!snapshot.isEmpty())
        QTimer::singleShot(snapDelay, &window, [&window, snapshot] {
            window.grab().save(snapshot);
            QApplication::quit();
        });

    return app.exec();
}
