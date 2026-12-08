#include "MainWindow.h"

#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QStatusBar>
#include <QVBoxLayout>
#include <QWidget>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    setWindowTitle(QStringLiteral("Smart Encoder"));
    resize(1120, 720);
    setMinimumSize(920, 600);

    auto *central = new QWidget(this);
    auto *root = new QVBoxLayout(central);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    root->addWidget(buildHeader());

    auto *placeholder = new QLabel(
        QStringLiteral("GUI em construcao - Fase 0 (esqueleto + tema)"));
    placeholder->setObjectName(QStringLiteral("placeholder"));
    placeholder->setAlignment(Qt::AlignCenter);
    root->addWidget(placeholder, 1);

    setCentralWidget(central);
    statusBar()->showMessage(QStringLiteral("Pronto."));
}

QWidget *MainWindow::buildHeader()
{
    auto *header = new QFrame;
    header->setObjectName(QStringLiteral("header"));

    auto *lay = new QHBoxLayout(header);
    lay->setContentsMargins(18, 14, 18, 14);
    lay->setSpacing(14);

    auto *wordmark = new QLabel(
        QStringLiteral("SMART<span style='color:#2dd4bf'>ENCODER</span>"));
    wordmark->setObjectName(QStringLiteral("wordmark"));
    wordmark->setTextFormat(Qt::RichText);

    auto *sub = new QLabel(QStringLiteral("TRANSCODE · NOTCHLC + WAV"));
    sub->setObjectName(QStringLiteral("subLabel"));

    lay->addWidget(wordmark);
    lay->addWidget(sub);
    lay->addStretch(1);

    return header;
}
