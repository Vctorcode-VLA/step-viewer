// 设置系统标题栏的底色，让它与窗口内容同色。只有 Windows 11 支持，其他系统上什么也不做。
#pragma once

#include <QColor>
#include <QWindow>

#ifdef _WIN32
void SetWindowCaptionColor(WId window, const QColor& color);
#else
inline void SetWindowCaptionColor(WId, const QColor&) {}
#endif
