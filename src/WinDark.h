#pragma once

#include <QtGlobal>

// Ativa a barra de titulo escura em Windows (no-op noutros SO).
// Recebe o winId() da janela (quintptr).
void enableDarkTitleBar(quintptr window);
