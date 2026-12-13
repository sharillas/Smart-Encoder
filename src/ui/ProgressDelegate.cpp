#include "ProgressDelegate.h"

#include <QPainter>

#include "core/Job.h"
#include "core/Queue.h"

void ProgressDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option,
                             const QModelIndex &index) const
{
    const int pct = qBound(0, index.data(Queue::ProgressRole).toInt(), 100);
    const int st = index.data(Queue::StateRole).toInt();

    QRect r = option.rect.adjusted(10, 9, -10, -9);
    const double radius = 5.0;

    // Em curso: gradiente da marca (ciano -> azul do logotipo). Estados finais: cor solida.
    QBrush fill;
    if (st == int(JobState::Failed)) fill = QColor(0xf8, 0x71, 0x71);
    else if (st == int(JobState::Cancelled)) fill = QColor(0x64, 0x74, 0x8a);
    else if (st == int(JobState::Done)) fill = QColor(0x34, 0xd3, 0x99);
    else {
        QLinearGradient g(r.topLeft(), r.topRight());
        g.setColorAt(0.0, QColor(0x45, 0xc0, 0xf6));
        g.setColorAt(1.0, QColor(0x3a, 0x86, 0xf2));
        fill = g;
    }

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);

    // trilho
    painter->setPen(Qt::NoPen);
    painter->setBrush(QColor(0x14, 0x1c, 0x28));
    painter->drawRoundedRect(r, radius, radius);

    // preenchimento
    if (pct > 0) {
        QRect f = r;
        f.setWidth(int(r.width() * pct / 100.0));
        painter->setBrush(fill);
        painter->drawRoundedRect(f, radius, radius);
    }

    // texto
    painter->setPen(QColor(0xe6, 0xed, 0xf5));
    QFont fnt = option.font;
    fnt.setPointSize(9);
    painter->setFont(fnt);
    painter->drawText(r, Qt::AlignCenter, QStringLiteral("%1%").arg(pct));

    painter->restore();
}

QSize ProgressDelegate::sizeHint(const QStyleOptionViewItem &option,
                                 const QModelIndex &index) const
{
    QSize s = QStyledItemDelegate::sizeHint(option, index);
    s.setHeight(qMax(s.height(), 34));
    return s;
}
