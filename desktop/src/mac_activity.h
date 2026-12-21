// CardSpot desktop, macOS: see mac_activity.mm.
#pragma once

namespace desktop {

// Stops macOS slowing the app down (App Nap, timer coalescing) while it is open. Does nothing elsewhere.
#if defined(__APPLE__)
void keep_running_in_background();
#else
inline void keep_running_in_background() {}
#endif

} // namespace desktop
