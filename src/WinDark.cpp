#include "WinDark.h"

#ifdef Q_OS_WIN
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <dwmapi.h>

void enableDarkTitleBar(quintptr window)
{
    HWND hwnd = reinterpret_cast<HWND>(window);
    BOOL dark = TRUE;
    // 20 = DWMWA_USE_IMMERSIVE_DARK_MODE (Win10 20H1+); 19 = versao anterior.
    DwmSetWindowAttribute(hwnd, 20, &dark, sizeof(dark));
    DwmSetWindowAttribute(hwnd, 19, &dark, sizeof(dark));

    // Forca a cor da barra de titulo (Win11 22000+), independente da cor de
    // acento do sistema: 35 = CAPTION_COLOR, 36 = TEXT_COLOR, 34 = BORDER_COLOR.
    COLORREF caption = RGB(0x0d, 0x0f, 0x14);  // fundo da app
    COLORREF textcol = RGB(0xee, 0xf2, 0xf6);  // texto
    COLORREF border = RGB(0x24, 0x2a, 0x36);   // linha
    DwmSetWindowAttribute(hwnd, 35, &caption, sizeof(caption));
    DwmSetWindowAttribute(hwnd, 36, &textcol, sizeof(textcol));
    DwmSetWindowAttribute(hwnd, 34, &border, sizeof(border));

    // Forca o redesenho da moldura para aplicar de imediato.
    SetWindowPos(hwnd, nullptr, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
}
#else
void enableDarkTitleBar(quintptr) {}
#endif
