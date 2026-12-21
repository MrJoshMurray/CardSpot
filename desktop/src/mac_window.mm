// CardSpot desktop, macOS: a double-click on the toolbar acts like one on the title bar.
//
// With the toolbar unified with the title bar, the two look like one strip, but macOS only zooms the window for a
// double-click on the title itself: the toolbar is Qt's, so the click goes to Qt. This does the same as macOS would.
#include "mac_window.h"

#include <QWidget>

#import <AppKit/AppKit.h>

namespace desktop {

void title_bar_double_click(QWidget* window) {
    auto* view = reinterpret_cast<NSView*>(window->window()->winId());
    NSWindow* ns_window = view.window;
    if (ns_window == nil) return;

    NSUserDefaults* defaults = [NSUserDefaults standardUserDefaults];
    NSString* action = [defaults stringForKey:@"AppleActionOnDoubleClick"];   // Maximize, Minimize, Fill or None
    if (action == nil && [defaults boolForKey:@"AppleMiniaturizeOnDoubleClick"]) action = @"Minimize";
    if ([action isEqualToString:@"None"]) return;
    if ([action isEqualToString:@"Minimize"]) {
        [ns_window performMiniaturize:nil];
    } else {
        [ns_window performZoom:nil];   // Maximize (Zoom) and Fill
    }
}

} // namespace desktop
