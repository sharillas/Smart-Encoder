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
    QString snapshot, tab, edit;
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
        else
            files << args.at(i);
    }

    MainWindow window;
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
    if (!snapshot.isEmpty())
        QTimer::singleShot(4500, &window, [&window, snapshot] {
            window.grab().save(snapshot);
            QApplication::quit();
        });

    return app.exec();
}
