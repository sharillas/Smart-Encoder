#include "ProgressDelegate.h"

#include <QPainter>

#include "core/Job.h"
#include "core/Queue.h"

void ProgressDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option,
                             const QModelIndex &index) const
{
    const int pct = qBound(0, index.data(Queue::ProgressRole).toInt(), 100);
    const int st = index.data(Queue::StateRole).toInt();

    QColor fill(0x2d, 0xd4, 0xbf);                 // teal
    if (st == int(JobState::Failed)) fill = QColor(0xf8, 0x71, 0x71);
    else if (st == int(JobState::Cancelled)) fill = QColor(0x9a, 0xa3, 0xb2);
    else if (st == int(JobState::Done)) fill = QColor(0x34, 0xd3, 0x99);

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);

    QRect r = option.rect.adjusted(10, 9, -10, -9);
    const double radius = 5.0;

    // trilho
    painter->setPen(Qt::NoPen);
    painter->setBrush(QColor(0x17, 0x1b, 0x24));
    painter->drawRoundedRect(r, radius, radius);

    // preenchimento
    if (pct > 0) {
        QRect f = r;
        f.setWidth(int(r.width() * pct / 100.0));
        painter->setBrush(fill);
        painter->drawRoundedRect(f, radius, radius);
    }

    // texto
    painter->setPen(QColor(0xe6, 0xea, 0xf0));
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
