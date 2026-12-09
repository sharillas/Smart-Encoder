#pragma once

#include <QWidget>

class QToolButton;
class QFrame;
class QLayout;

// Seccao recolhivel estilo Adobe Media Encoder: cabecalho clicavel (seta)
// que mostra/esconde o conteudo. Varias podem estar abertas ao mesmo tempo.
class CollapsibleSection : public QWidget
{
    Q_OBJECT
public:
    explicit CollapsibleSection(const QString &title, bool expanded = true, QWidget *parent = nullptr);

    void setContentLayout(QLayout *content);
    void setExpanded(bool on);

private:
    QToolButton *m_btn = nullptr;
    QFrame *m_content = nullptr;
};
