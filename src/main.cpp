// Smart Encoder - ponto de entrada (C++/Qt).
#include <QApplication>
#include <QFile>
#include <QFont>

#include "MainWindow.h"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setApplicationName("Smart Encoder");
    app.setOrganizationName("Smart");
    app.setApplicationVersion("2.0.0");

    QFont base("Segoe UI", 10);
    app.setFont(base);

    // Tema (QSS) embebido nos recursos.
    QFile qss(QStringLiteral(":/theme.qss"));
    if (qss.open(QIODevice::ReadOnly | QIODevice::Text)) {
        app.setStyleSheet(QString::fromUtf8(qss.readAll()));
        qss.close();
    }

    MainWindow window;
    window.show();
    return app.exec();
}
