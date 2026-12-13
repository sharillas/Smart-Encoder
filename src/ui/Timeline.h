#pragma once

#include <QImage>
#include <QVector>
#include <QWidget>

#include "core/EditList.h"

// Timeline do editor: miniaturas, regua, IN/OUT, cortes, marca A->B e cabeca.
class Timeline : public QWidget
{
    Q_OBJECT
public:
    explicit Timeline(QWidget *parent = nullptr);

    void setDuration(double d);
    void setPosition(double t);
    void setEdit(const EditList &e);
    void setMarks(double a, double b);       // < 0 = sem marca
    void setThumbCount(int n);
    void setThumb(int i, const QImage &img);
    void clearThumbs();

    QSize sizeHint() const override { return {600, 104}; }
    QSize minimumSizeHint() const override { return {200, 104}; }

signals:
    void seekRequested(double t);

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;

private:
    QRectF track() const;
    double xToTime(double x) const;
    double timeToX(double t) const;

    double m_dur = 0.0, m_pos = 0.0;
    double m_markA = -1.0, m_markB = -1.0;
    EditList m_edit;
    QVector<QImage> m_thumbs;
};
