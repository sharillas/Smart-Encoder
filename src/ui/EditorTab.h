#pragma once

#include <QImage>
#include <QWidget>

#include "core/EditList.h"

class QComboBox;
class QLabel;
class QPushButton;
class Queue;
class Timeline;
class FrameGrabber;

// Mostra um frame com letterbox (pre-visualizacao do editor).
class FrameView : public QWidget
{
    Q_OBJECT
public:
    explicit FrameView(QWidget *parent = nullptr);
    void setImage(const QImage &img) { m_img = img; update(); }
    void setMessage(const QString &m) { m_msg = m; update(); }
    void setBusy(bool b) { m_busy = b; update(); }

protected:
    void paintEvent(QPaintEvent *) override;

private:
    QImage m_img;
    QString m_msg;
    bool m_busy = false;
};

// Separador EDITOR: IN/OUT e cortes no meio, por item da fila, antes de converter.
class EditorTab : public QWidget
{
    Q_OBJECT
public:
    explicit EditorTab(Queue *queue, QWidget *parent = nullptr);

    void openRow(int row);          // abre um item da fila no editor

protected:
    void showEvent(QShowEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;

private:
    void refreshFiles();
    void loadCurrent();
    void seek(double t);
    void stepFrames(int n);
    void setIn();
    void setOut();
    void markA();
    void markB();
    void cutSelection();
    void undoCut();
    void resetEdit();
    void commit();                  // grava a edicao no item da fila
    void updateLabels();
    void requestThumbs();
    double frameTime(double t) const;   // arredonda ao frame
    double fps() const;

    Queue *m_queue;
    int m_row = -1;
    double m_dur = 0.0, m_fps = 25.0, m_pos = 0.0;
    double m_markA = -1.0, m_markB = -1.0;
    EditList m_edit;
    bool m_loadingCombo = false;
    bool m_thumbsFor = false;       // miniaturas ja pedidas para o item atual
    int m_thumbW = 0;

    QComboBox *m_fileCombo = nullptr;
    QLabel *m_infoLabel = nullptr;
    FrameView *m_view = nullptr;
    Timeline *m_timeline = nullptr;
    QLabel *m_timeLabel = nullptr;
    QLabel *m_summary = nullptr;
    QWidget *m_controls = nullptr;
    QPushButton *m_cutBtn = nullptr;
    QPushButton *m_undoBtn = nullptr;
    FrameGrabber *m_preview = nullptr;
    FrameGrabber *m_strip = nullptr;
};
