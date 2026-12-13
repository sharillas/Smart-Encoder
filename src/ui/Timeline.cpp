#include "Timeline.h"

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>

#include <cmath>

namespace
{
const QColor kBg("#0f151e");
const QColor kTrack("#141c28");
const QColor kBorder("#283345");
const QColor kText("#64748a");
const QColor kAccent("#38b6f5");
const QColor kCut("#f87171");
const int kRulerH = 18;
}

Timeline::Timeline(QWidget *parent) : QWidget(parent)
{
    setMouseTracking(false);
    setCursor(Qt::PointingHandCursor);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setFixedHeight(104);
}

void Timeline::setDuration(double d) { m_dur = d; update(); }
void Timeline::setPosition(double t) { m_pos = t; update(); }
void Timeline::setEdit(const EditList &e) { m_edit = e; update(); }
void Timeline::setMarks(double a, double b) { m_markA = a; m_markB = b; update(); }
void Timeline::setThumbCount(int n) { m_thumbs = QVector<QImage>(n); update(); }
void Timeline::clearThumbs() { m_thumbs.clear(); update(); }
void Timeline::setThumb(int i, const QImage &img)
{
    if (i >= 0 && i < m_thumbs.size()) {
        m_thumbs[i] = img;
        update();
    }
}

QRectF Timeline::track() const
{
    return QRectF(8, kRulerH + 4, width() - 16, height() - kRulerH - 10);
}

double Timeline::timeToX(double t) const
{
    const QRectF r = track();
    return m_dur > 0 ? r.left() + r.width() * std::clamp(t / m_dur, 0.0, 1.0) : r.left();
}

double Timeline::xToTime(double x) const
{
    const QRectF r = track();
    return m_dur > 0 ? std::clamp((x - r.left()) / r.width(), 0.0, 1.0) * m_dur : 0.0;
}

void Timeline::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const QRectF r = track();

    // Regua: intervalo "redondo" com ~8-12 marcas.
    p.setPen(kText);
    QFont f = font();
    f.setPointSizeF(7.5);
    p.setFont(f);
    if (m_dur > 0) {
        static const double steps[] = {0.1, 0.25, 0.5, 1, 2, 5, 10, 15, 30, 60, 120, 300, 600, 1800, 3600};
        double step = steps[0];
        for (double s : steps) {
            step = s;
            if (m_dur / s <= 12)
                break;
        }
        for (double t = 0; t <= m_dur + 1e-9; t += step) {
            const double x = timeToX(t);
            p.drawLine(QPointF(x, kRulerH - 4), QPointF(x, kRulerH));
            const QString lab = fmtTime(t, step < 1);
            const int w = p.fontMetrics().horizontalAdvance(lab);
            if (x + w / 2 < width() - 2 && x - w / 2 > 0)
                p.drawText(QPointF(x - w / 2.0, kRulerH - 6), lab);
        }
    }

    // Faixa + miniaturas.
    QPainterPath clip;
    clip.addRoundedRect(r, 6, 6);
    p.save();
    p.setClipPath(clip);
    p.fillRect(r, kTrack);
    if (!m_thumbs.isEmpty()) {
        const double tw = r.width() / m_thumbs.size();
        for (int i = 0; i < m_thumbs.size(); ++i) {
            const QImage &im = m_thumbs.at(i);
            if (im.isNull())
                continue;
            const QRectF cell(r.left() + i * tw, r.top(), tw + 0.5, r.height());
            // "cover": preenche a celula, corta o excesso ao centro.
            const QSizeF s = QSizeF(im.size()).scaled(cell.size(), Qt::KeepAspectRatioByExpanding);
            const QRectF src(0, 0, im.width(), im.height());
            const double sx = im.width() * (1.0 - cell.width() / s.width()) / 2.0;
            const double sy = im.height() * (1.0 - cell.height() / s.height()) / 2.0;
            p.drawImage(cell, im, src.adjusted(sx, sy, -sx, -sy));
        }
    }
    p.fillRect(r, QColor(10, 14, 21, 70));   // uniformiza o tom

    if (m_dur > 0) {
        // Fora do IN/OUT: escurecido.
        const double inX = timeToX(m_edit.in);
        const double outX = timeToX(m_edit.out < 0 ? m_dur : m_edit.out);
        const QColor dim(5, 8, 12, 200);
        p.fillRect(QRectF(r.left(), r.top(), inX - r.left(), r.height()), dim);
        p.fillRect(QRectF(outX, r.top(), r.right() - outX, r.height()), dim);

        // Cortes: vermelho tracejado.
        QBrush hatch(QColor(248, 113, 113, 120), Qt::BDiagPattern);
        for (const Segment &s : m_edit.cuts) {
            const QRectF c(timeToX(s.a), r.top(), timeToX(s.b) - timeToX(s.a), r.height());
            p.fillRect(c, QColor(60, 14, 18, 190));
            p.fillRect(c, hatch);
        }

        // Selecao A->B.
        if (m_markA >= 0) {
            const double ax = timeToX(m_markA);
            const double bx = m_markB >= 0 ? timeToX(m_markB) : ax;
            const QRectF sel(std::min(ax, bx), r.top(), std::abs(bx - ax), r.height());
            p.fillRect(sel, QColor(56, 182, 245, 55));
            p.setPen(QPen(kAccent, 1, Qt::DashLine));
            p.drawLine(QPointF(ax, r.top()), QPointF(ax, r.bottom()));
            if (m_markB >= 0)
                p.drawLine(QPointF(bx, r.top()), QPointF(bx, r.bottom()));
        }
    }
    p.restore();

    p.setPen(QPen(kBorder, 1));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(r, 6, 6);

    if (m_dur <= 0)
        return;

    // Pegas de IN/OUT (colchetes).
    auto bracket = [&](double x, bool left) {
        p.setPen(QPen(QColor("#e6edf5"), 2));
        const double d = left ? 6 : -6;
        p.drawLine(QPointF(x, r.top() + 1), QPointF(x, r.bottom() - 1));
        p.drawLine(QPointF(x, r.top() + 1), QPointF(x + d, r.top() + 1));
        p.drawLine(QPointF(x, r.bottom() - 1), QPointF(x + d, r.bottom() - 1));
    };
    if (m_edit.in > 0)
        bracket(timeToX(m_edit.in), true);
    if (m_edit.out >= 0)
        bracket(timeToX(m_edit.out), false);

    // Cabeca de leitura.
    const double px = timeToX(m_pos);
    p.setPen(QPen(kAccent, 2));
    p.drawLine(QPointF(px, r.top() - 4), QPointF(px, r.bottom() + 2));
    QPainterPath head;
    head.moveTo(px - 6, r.top() - 10);
    head.lineTo(px + 6, r.top() - 10);
    head.lineTo(px, r.top() - 3);
    head.closeSubpath();
    p.setPen(Qt::NoPen);
    p.setBrush(kAccent);
    p.drawPath(head);
}

void Timeline::mousePressEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton && m_dur > 0)
        emit seekRequested(xToTime(e->position().x()));
}

void Timeline::mouseMoveEvent(QMouseEvent *e)
{
    if ((e->buttons() & Qt::LeftButton) && m_dur > 0)
        emit seekRequested(xToTime(e->position().x()));
}
