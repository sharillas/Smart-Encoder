#pragma once

#include <QMainWindow>

class QWidget;

// Janela principal do Smart Encoder.
class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);

private:
    QWidget *buildHeader();
};
