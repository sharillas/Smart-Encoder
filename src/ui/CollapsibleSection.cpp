#include "CollapsibleSection.h"

#include <QFrame>
#include <QLayout>
#include <QToolButton>
#include <QVBoxLayout>

CollapsibleSection::CollapsibleSection(const QString &title, bool expanded, QWidget *parent)
    : QWidget(parent)
{
    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);

    m_btn = new QToolButton;
    m_btn->setObjectName(QStringLiteral("sectionHeader"));
    m_btn->setText(title);
    m_btn->setCheckable(true);
    m_btn->setChecked(expanded);
    m_btn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_btn->setArrowType(expanded ? Qt::DownArrow : Qt::RightArrow);
    m_btn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_btn->setCursor(Qt::PointingHandCursor);

    m_content = new QFrame;
    m_content->setObjectName(QStringLiteral("sectionContent"));
    m_content->setVisible(expanded);

    v->addWidget(m_btn);
    v->addWidget(m_content);

    connect(m_btn, &QToolButton::toggled, this, [this](bool on) {
        m_btn->setArrowType(on ? Qt::DownArrow : Qt::RightArrow);
        m_content->setVisible(on);
    });
}

void CollapsibleSection::setContentLayout(QLayout *content)
{
    if (m_content->layout())
        delete m_content->layout();
    content->setContentsMargins(14, 12, 14, 14);
    m_content->setLayout(content);
}

void CollapsibleSection::setExpanded(bool on)
{
    m_btn->setChecked(on);
}
