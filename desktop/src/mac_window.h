// CardSpot desktop, macOS: see mac_window.mm.
#pragma once

class QWidget;

namespace desktop {

// Does what a double-click on the window's title bar does, as set in System Settings (Desktop & Dock): zoom (the
// default) or minimise. The toolbar shares the title bar's look on macOS, so a double-click there should do the same.
#if defined(__APPLE__)
void title_bar_double_click(QWidget* window);
#else
inline void title_bar_double_click(QWidget*) {}
#endif

} // namespace desktop
