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
    QStringList files;
    bool run = false;
    const QStringList args = app.arguments();
    for (int i = 1; i < args.size(); ++i) {
        if (args.at(i) == QStringLiteral("--run"))
            run = true;
        else
            files << args.at(i);
    }

    MainWindow window;
    window.show();

    if (!files.isEmpty())
        window.enqueue(files);
    if (run)
        QTimer::singleShot(600, &window, [&window] { window.requestStart(); });

    return app.exec();
}
