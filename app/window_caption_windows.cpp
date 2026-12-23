#include "app/window_caption.h"

// OpenCASCADE 的 CMake 目标把它定为 Windows 7，见 power_throttling_windows.cpp
#undef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#include <windows.h>

#include <dwmapi.h>

void SetWindowCaptionColor(WId window, const QColor& color)
{
    const COLORREF value = RGB(color.red(), color.green(), color.blue());
    // 失败时忽略：Windows 10 没有这个属性，标题栏保持系统的颜色
    DwmSetWindowAttribute(reinterpret_cast<HWND>(window), DWMWA_CAPTION_COLOR, &value, sizeof(value));
}
